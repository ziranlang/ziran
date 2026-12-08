#define _GNU_SOURCE

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "cli.h"

/* ---- resolver ---- */

ImageInfo *resolver_find(Resolver *r, const char *id) {
  for (int i = 0; i < r->nimages; i++) {
    if (!strcmp(r->images[i].id, id)) {
      return &r->images[i];
    }
  }
  return NULL;
}

static void cache_path(Resolver *r, const char *digest, int app, char *out,
                       size_t cap) {
  (void)app;
  snprintf(out, cap, "%s/%s.zx", r->cache, digest);
}

static void pack_image(const char *base, const ModuleCfg *mod, const char *identity,
                       int kind, const char *dest, const char *export_list, int probe) {
  char source[4096];
  if (mod->source[0] == '/') {
    snprintf(source, sizeof source, "%s", mod->source);
  } else {
    snprintf(source, sizeof source, "%s/%s", base, mod->source);
  }
  char source_abs[4096];
  if (!realpath(source, source_abs)) {
    bundle_fatal("%s: cannot resolve source %s: %s", identity, source, strerror(errno));
  }
  char argv[16][4096];
  char *run[17];
  int n = 0;
  snprintf(argv[n++], sizeof argv[0], "build/pack");
  snprintf(argv[n++], sizeof argv[0], "%s", source_abs);
  snprintf(argv[n++], sizeof argv[0], "--id");
  snprintf(argv[n++], sizeof argv[0], "%s", identity);
  snprintf(argv[n++], sizeof argv[0], "-o");
  snprintf(argv[n++], sizeof argv[0], "%s", dest);
  if (!kind) {
    snprintf(argv[n++], sizeof argv[0], "--library");
  }
  if (probe) {
    snprintf(argv[n++], sizeof argv[0], "--probe");
  }
  if (export_list) {
    snprintf(argv[n++], sizeof argv[0], "--module-images");
    snprintf(argv[n++], sizeof argv[0], "%s", export_list);
  }
  char catalog_path[4096];
  catalog_path[0] = 0;
  char *catalog_dir = NULL;
  if (mod->nfiles) {
    catalog_dir = pkg_temp_dir("ziran-catalog-");
    pkg_path(catalog_path, sizeof catalog_path, catalog_dir, "catalog.txt");
    FILE *cf = fopen(catalog_path, "wb");
    if (!cf) {
      bundle_fatal("%s: cannot write catalog: %s", identity, strerror(errno));
    }
    for (int i = 0; i < mod->nfiles; i++) {
      char fpath[4096];
      if (mod->files[i][0] == '/') {
        snprintf(fpath, sizeof fpath, "%s", mod->files[i]);
      } else {
        snprintf(fpath, sizeof fpath, "%s/%s", base, mod->files[i]);
      }
      size_t flen;
      unsigned char *fdata = read_file(fpath, &flen);
      fprintf(cf, "== %d\n", i);
      fwrite(fdata, 1, flen, cf);
      fputc('\n', cf);
      free(fdata);
    }
    fclose(cf);
    snprintf(argv[n++], sizeof argv[0], "--catalog");
    snprintf(argv[n++], sizeof argv[0], "%s", catalog_path);
  }
  for (int i = 0; i < n; i++) {
    run[i] = argv[i];
  }
  run[n] = NULL;
  int status = pkg_run(run, environ);
  if (catalog_dir) {
    pkg_remove_tree(catalog_dir);
    free(catalog_dir);
  }
  if (status) {
    bundle_fatal("%s: pack failed with status %d", identity, status);
  }
}

/* Validate, hash and cache an image; returns its dependency list. */
static void store_image(Resolver *r, const char *identity, int kind,
                        unsigned char *data, size_t len, const char *version,
                        Dependency *deps, int *ndeps) {
  parse_image_prefix(data, len, identity, kind, deps, ndeps);
  char digest[65];
  sha256_hex(data, len, digest);
  char path[4096];
  cache_path(r, digest, kind, path, sizeof path);
  struct stat st;
  if (stat(path, &st)) {
    atomic_write(path, data, len);
  } else {
    size_t have = 0;
    unsigned char *existing = read_file(path, &have);
    char existing_hex[65];
    sha256_hex(existing, have, existing_hex);
    free(existing);
    if (strcmp(existing_hex, digest)) {
      bundle_fatal("corrupt shared image: %s", path);
    }
  }
  if (r->nimages >= MAX_MODULES) {
    bundle_fatal("too many images in one graph");
  }
  ImageInfo *item = &r->images[r->nimages++];
  snprintf(item->id, sizeof item->id, "%s", identity);
  snprintf(item->kind, sizeof item->kind, "%s", kind ? "app" : "library");
  snprintf(item->path, sizeof item->path, "%s", path);
  snprintf(item->sha256, sizeof item->sha256, "%s", digest);
  snprintf(item->version, sizeof item->version, "%s", version);
}

void resolve_image(Resolver *r, const char *identity, int kind);

static void resolve_local(Resolver *r, ModuleCfg *mod, const char *identity, int kind) {
  char *stage = pkg_temp_dir("ziran-pack-");
  char output[4096];
  pkg_path(output, sizeof output, stage, "image");
  /* Probe pass: parse-only image listing the imports. */
  pack_image(r->manifest->directory, mod, identity, kind, output, NULL, 1);
  size_t len;
  unsigned char *data = read_file(output, &len);
  Dependency deps[MAX_DEPS];
  int ndeps;
  parse_image_prefix(data, len, identity, kind, deps, &ndeps);
  free(data);
  /* Resolve dependencies first so their export signatures are available. */
  for (int i = 0; i < ndeps; i++) {
    resolve_image(r, deps[i].id, deps[i].app);
  }
  /* One dependency image per unique module id, listed for the packer. */
  char listpath[4096];
  pkg_path(listpath, sizeof listpath, stage, "exports.txt");
  FILE *lf = fopen(listpath, "w");
  if (!lf) {
    bundle_fatal("%s: cannot write export list: %s", identity, strerror(errno));
  }
  for (int i = 0; i < ndeps; i++) {
    const char *id = deps[i].id;
    int seen = 0;
    for (int j = 0; j < i && !seen; j++) {
      if (!strcmp(deps[j].id, id)) {
        seen = 1;
      }
    }
    if (seen) {
      continue;
    }
    ImageInfo *dep = resolver_find(r, id);
    if (!dep || dep->kind[0] == 'a') {
      continue;
    }
    fprintf(lf, "%s=%s\n", dep->id, dep->path);
  }
  fclose(lf);
  pack_image(r->manifest->directory, mod, identity, kind, output, listpath, 0);
  data = read_file(output, &len);
  store_image(r, identity, kind, data, len, "local", deps, &ndeps);
  free(data);
  pkg_remove_tree(stage);
  free(stage);
}

/* Return 1 when exactly one registry file entry matches filename. */
static int find_file_digest(const char *files, const char *filename, char *digest,
                            size_t cap) {
  const char *p = json_skip_space(files);
  int matches = 0;

  digest[0] = 0;
  if (*p == '[') {
    p++;
    while (*p && *p != ']') {
      p = json_skip_space(p);
      if (*p != '{') {
        break;
      }
      const char *object_end = json_skip_value(p);
      char entry_name[256], entry_sha[128];
      int has_name = json_object_string(p, "name", entry_name, sizeof entry_name);
      int has_sha = json_object_string(p, "sha256", entry_sha, sizeof entry_sha);
      if (has_name && !strcmp(entry_name, filename)) {
        matches++;
        if (has_sha) {
          snprintf(digest, cap, "%s", entry_sha);
        }
      }
      p = json_skip_space(object_end);
      if (*p == ',') {
        p++;
      }
    }
  }
  return matches == 1;
}

static void resolve_registry(Resolver *r, ModuleCfg *mod, const char *identity,
                             int kind) {
  struct stat st;
  const char *slash = strchr(identity, '/');
  if (!slash || strchr(slash + 1, '/')) {
    bundle_fatal("%s: provide a local source or use a Gitea owner/package ID",
                 identity);
  }
  char owner[128], package[128], owner_enc[256], package_enc[256], version_enc[128];
  snprintf(owner, sizeof owner, "%.*s", (int)(slash - identity), identity);
  snprintf(package, sizeof package, "%s", slash + 1);
  percent_encode(owner, owner_enc, sizeof owner_enc);
  percent_encode(package, package_enc, sizeof package_enc);
  char base[512];
  snprintf(base, sizeof base, "/api/v1/packages/%s/generic/%s", owner_enc, package_enc);
  const char *wanted = mod->version[0] ? mod->version : "latest";
  char path[768];
  if (!strcmp(wanted, "latest")) {
    snprintf(path, sizeof path, "%s/-/latest", base);
  } else {
    percent_encode(wanted, version_enc, sizeof version_enc);
    snprintf(path, sizeof path, "%s/%s", base, version_enc);
  }
  char *record = http_get_text(r->registry, r->auth, path);
  char version[128], name[128], type[64];
  if (!json_object_string(record, "version", version, sizeof version)) {
    bundle_fatal("%s: registry returned no version", identity);
  }
  if (!json_object_string(record, "name", name, sizeof name) ||
      !json_object_string(record, "type", type, sizeof type)) {
    bundle_fatal("%s: malformed registry record", identity);
  }
  if (strcmp(name, package) || strcmp(type, "generic")) {
    bundle_fatal("%s: registry returned another package", identity);
  }

  percent_encode(version, version_enc, sizeof version_enc);
  snprintf(path, sizeof path, "%s/%s/files", base, version_enc);
  char *files = http_get_text(r->registry, r->auth, path);

  char digest[65] = {0};
  char filename[256] = {0};
  int found = 0;
  if (mod->file[0]) {
    snprintf(filename, sizeof filename, "%s", mod->file);
    found = find_file_digest(files, filename, digest, sizeof digest);
  } else {
    snprintf(filename, sizeof filename, "%s.zx", package);
    if (find_file_digest(files, filename, digest, sizeof digest)) {
      found = 1;
    }
  }
  if (!found) {
    bundle_fatal("%s@%s: expected exactly one %s", identity, version, filename);
  }
  if (strlen(digest) != 64) {
    bundle_fatal("%s: missing SHA-256", identity);
  }
  for (const char *q = digest; *q; q++) {
    if (!isxdigit((unsigned char)*q)) {
      bundle_fatal("%s: missing SHA-256", identity);
    }
  }

  char cache[4096];
  cache_path(r, digest, kind, cache, sizeof cache);
  unsigned char *data;
  size_t len;
  if (!stat(cache, &st)) {
    data = read_file(cache, &len);
  } else {
    snprintf(path, sizeof path, "/api/packages/%s/generic/%s/%s", owner_enc,
             package_enc, version_enc);
    char filename_enc[512], file_path[1024];
    percent_encode(filename, filename_enc, sizeof filename_enc);
    snprintf(file_path, sizeof file_path, "%s/%s", path, filename_enc);
    char *stage = pkg_temp_dir("ziran-fetch-");
    char download[4096];
    pkg_path(download, sizeof download, stage, "image");
    http_get_file(r->registry, r->auth, file_path, download);
    data = read_file(download, &len);
    pkg_remove_tree(stage);
    free(stage);
  }
  char actual[65];
  sha256_hex(data, len, actual);
  if (strcmp(actual, digest)) {
    bundle_fatal("%s@%s: SHA-256 mismatch", identity, version);
  }
  if (kind == 2) {
    /* The ZX container does not encode its kind in the name; read it. */
    if (len >= 8 && !memcmp(data, ZX_APP_MAGIC, 4)) {
      kind = 1;
    } else if (len >= 8 && !memcmp(data, ZX_LIBRARY_MAGIC, 4)) {
      kind = 0;
    } else {
      bundle_fatal("%s: not a ZX image", identity);
    }
  }
  Dependency deps[MAX_DEPS];
  int ndeps;
  store_image(r, identity, kind, data, len, version, deps, &ndeps);
  free(data);
  for (int i = 0; i < ndeps; i++) {
    resolve_image(r, deps[i].id, deps[i].app);
  }
}

/* Registry images are immutable; local images require dependency signatures
 * before compilation, so diagnose local cycles rather than recursing forever. */
void resolve_image(Resolver *r, const char *identity, int kind) {
  check_module_id(identity);
  ImageInfo *known = resolver_find(r, identity);
  if (known) {
    if (kind == 2) {
      return;
    }
    if ((known->kind[0] == 'a') != kind) {
      bundle_fatal("conflicting image kinds: %s", identity);
    }
    return;
  }
  for (int i = 0; i < r->nresolving; i++) {
    if (!strcmp(r->resolving[i], identity)) {
      bundle_fatal("local module dependency cycle: %s", identity);
    }
  }
  if (r->nresolving >= MAX_MODULES) {
    bundle_fatal("too many modules in one graph");
  }
  snprintf(r->resolving[r->nresolving++], BUNDLE_MAX_APP_ID, "%s", identity);
  ModuleCfg *mod = manifest_module(r->manifest, identity);
  if (!mod) {
    if (r->manifest->nmodules >= MAX_MODULES) {
      bundle_fatal("too many modules in one graph");
    }
    mod = &r->manifest->modules[r->manifest->nmodules++];
    snprintf(mod->id, sizeof mod->id, "%s", identity);
    snprintf(mod->kind, sizeof mod->kind, "%s",
             kind == 2 ? ""
             : kind    ? "app"
                       : "library");
  }
  if (kind == 2) {
    if (!strcmp(mod->kind, "library")) {
      kind = 0;
    } else if (!strcmp(mod->kind, "app")) {
      kind = 1;
    }
  } else if ((mod->kind[0] == 'a') != kind) {
    bundle_fatal("%s: manifest kind conflicts with import", identity);
  }
  if (mod->has_source) {
    resolve_local(r, mod, identity, kind);
  } else {
    resolve_registry(r, mod, identity, kind);
  }
  r->nresolving--;
}

/* ---- graph output and commands ---- */

static void json_escape(Buf *b, const char *text) {
  for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
    if (*p == '"' || *p == '\\') {
      buf_printf(b, "\\%c", *p);
    } else if (*p < 32) {
      buf_printf(b, "\\u%04x", *p);
    } else {
      buf_add(b, (const char *)p, 1);
    }
  }
}

void resolver_add_root(Manifest *m, const char *id, const char *source) {
  check_module_id(id);
  if (manifest_module(m, id)) {
    bundle_fatal("root app must not also be declared in modules");
  }
  if (m->nmodules >= MAX_MODULES) {
    bundle_fatal("manifest declares too many modules");
  }
  ModuleCfg *mod = &m->modules[m->nmodules++];
  snprintf(mod->id, sizeof mod->id, "%s", id);
  snprintf(mod->source, sizeof mod->source, "%s", source);
  mod->has_source = 1;
  snprintf(mod->kind, sizeof mod->kind, "app");
}

void write_graph(Resolver *r, const char *root, const char *out) {
  Buf b = {0};
  buf_printf(&b, "{\n  \"format\": 1,\n  \"root\": \"");
  json_escape(&b, root);
  buf_puts(&b, "\",\n  \"images\": {");
  for (int i = 0; i < r->nimages; i++) {
    ImageInfo *item = &r->images[i];
    buf_puts(&b, i ? ",\n" : "\n");
    buf_puts(&b, "    \"");
    json_escape(&b, item->id);
    buf_puts(&b, "\": {\n      \"kind\": \"");
    json_escape(&b, item->kind);
    buf_puts(&b, "\",\n      \"path\": \"");
    json_escape(&b, item->path);
    buf_puts(&b, "\",\n      \"sha256\": \"");
    json_escape(&b, item->sha256);
    buf_puts(&b, "\",\n      \"version\": \"");
    json_escape(&b, item->version);
    buf_puts(&b, "\"\n    }");
  }
  buf_puts(&b, r->nimages ? "\n  }\n}\n" : "}\n");
  char path[4096];
  pkg_path(path, sizeof path, out, "graph.json");
  atomic_write(path, (const unsigned char *)b.data, b.len);
  free(b.data);
}

void resolver_setup(Resolver *r, Manifest *m) {
  memset(r, 0, sizeof *r);
  snprintf(r->registry, sizeof r->registry, "%s", m->registry);
  r->manifest = m;
  size_t n = strlen(r->registry);
  while (n && r->registry[n - 1] == '/') {
    r->registry[--n] = 0;
  }
  const char *cache_base = getenv("XDG_CACHE_HOME");
  if (cache_base && *cache_base) {
    snprintf(r->cache, sizeof r->cache, "%s/ziran/images", cache_base);
  } else {
    const char *home = getenv("HOME");
    if (!home || !*home) {
      home = "/root";
    }
    snprintf(r->cache, sizeof r->cache, "%s/.cache/ziran/images", home);
  }
  registry_auth(r->registry, r->auth, sizeof r->auth);
}

int publish_manifest(Manifest *m, const char *version) {
  Resolver resolver;
  resolver_setup(&resolver, m);
  char auth[1600];
  char registry[512];
  snprintf(registry, sizeof registry, "%s", m->registry);
  size_t n = strlen(registry);
  while (n && registry[n - 1] == '/') {
    registry[--n] = 0;
  }
  registry_auth(registry, auth, sizeof auth);
  int published = 0;
  for (int i = 0; i < m->nmodules; i++) {
    ModuleCfg *mod = &m->modules[i];
    if (!mod->has_source) {
      continue;
    }
    int kind = strcmp(mod->kind, "library") != 0;
    if (strcmp(mod->kind, "app") && strcmp(mod->kind, "library")) {
      bundle_fatal("%s: unknown module kind: %s", mod->id, mod->kind);
    }
    const char *slash = strchr(mod->id, '/');
    if (!slash || strchr(slash + 1, '/')) {
      bundle_fatal("%s: publishable module IDs are owner/package", mod->id);
    }
    char owner[128], package[128], owner_enc[256], package_enc[256], version_enc[128];
    snprintf(owner, sizeof owner, "%.*s", (int)(slash - mod->id), mod->id);
    snprintf(package, sizeof package, "%s", slash + 1);
    percent_encode(owner, owner_enc, sizeof owner_enc);
    percent_encode(package, package_enc, sizeof package_enc);
    percent_encode(version, version_enc, sizeof version_enc);
    resolve_image(&resolver, mod->id, kind);
    ImageInfo *image = resolver_find(&resolver, mod->id);
    const char *output = image->path;
    char filename[300], path[1024];
    size_t len;
    unsigned char *data = read_file(output, &len);
    Dependency deps[MAX_DEPS];
    int ndeps;
    parse_image_prefix(data, len, mod->id, kind, deps, &ndeps);
    snprintf(filename, sizeof filename, "%s.zx", package);
    char filename_enc[512];
    percent_encode(filename, filename_enc, sizeof filename_enc);
    snprintf(path, sizeof path, "/api/packages/%s/generic/%s/%s/%s", owner_enc,
             package_enc, version_enc, filename_enc);
    http_put_file(registry, auth, path, output);
    published++;
    printf("published %s@%s (%zu bytes)\n", mod->id, version, len);
    free(data);
  }
  if (!published) {
    bundle_fatal("manifest has no local modules to publish");
  }
  return 0;
}

void stage_assets(Resolver *r, const char *root, const char *out) {
  char assets[4096], modules_dir[4096], path[4096];
  pkg_path(assets, sizeof assets, out, "assets");
  pkg_path(modules_dir, sizeof modules_dir, assets, "modules");
  pkg_mkdir_p(modules_dir);
  ImageInfo *item = resolver_find(r, root);
  if (!item) {
    bundle_fatal("%s: missing root image", root);
  }
  size_t len;
  unsigned char *data = read_file(item->path, &len);
  pkg_path(path, sizeof path, assets, "app.zx");
  pkg_write(path, data, len, 0644);
  free(data);
  int extra = 0;
  for (int i = 0; i < r->nimages; i++) {
    item = &r->images[i];
    if (!strcmp(item->id, root)) {
      continue;
    }
    char name[BUNDLE_MAX_APP_ID + 8];
    snprintf(name, sizeof name, "%s", item->id);
    for (char *q = name; *q; q++) {
      if (*q == '/') {
        *q = '+';
      }
    }
    strcat(name, ".zx");
    pkg_path(path, sizeof path, modules_dir, name);
    data = read_file(item->path, &len);
    pkg_write(path, data, len, 0644);
    free(data);
    extra++;
  }
  printf("app.zx + %d module assets\n", extra);
}
