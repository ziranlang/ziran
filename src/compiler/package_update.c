#define _GNU_SOURCE
#include "packages.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "../platform/process.h"
#include <unistd.h>
#include "../platform/compat.h"

#define REGISTRY "https://git.waozi.xyz"
#define USER_AGENT                                                                     \
  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) "            \
  "Chrome/131.0 Safari/537.36"

typedef struct {
  Arena arena;
  ZxRuntime runtime;
  const char *root, *registry, *stage, *transfer, *modules, *previous;
  const char *links, *previous_links;
  FILE *headers;
  HostLock *guard;
  ZxValue records, local_links, latest_indexes, sources, requests;
  int moved, saved, moved_links, saved_links;
} Project;

static Project project;

static void cleanup(void) {
  if ((project.moved_links && host_unlink(project.links)) ||
      (project.saved_links && host_rename(project.previous_links, project.links))) {
    fprintf(stderr, "ziran: cannot roll back %s: %s\n", project.links, strerror(errno));
    return;
  }
  if (project.moved &&
      host_rename(project.modules,
                  package_path(&project.arena, project.transfer, "failed"))) {
    fprintf(stderr, "ziran: failed to roll back %s: %s\n", project.modules,
            strerror(errno));
    return;
  }
  if (project.saved && host_rename(project.previous, project.modules)) {
    fprintf(stderr, "ziran: previous installation is at %s\n", project.previous);
    return;
  }
  if (project.transfer && project.transfer != project.stage &&
      host_remove_tree(project.transfer)) {
    fprintf(stderr, "ziran: cannot remove install transaction %s\n", project.transfer);
  }
  if (project.stage && host_remove_tree(project.stage)) {
    fprintf(stderr, "ziran: cannot remove staging directory %s\n", project.stage);
  }
  if (project.headers) {
    fclose(project.headers);
  }
  host_unlock(project.guard);
  zx_dispose(&project.runtime);
  source_free(&project.arena);
}

static void write_file(const char *path, const char *data, size_t size) {
  FILE *out = host_fopen(path, "wb");
  if (!out || fwrite(data, 1, size, out) != size || fclose(out)) {
    zx_error("cannot write %s: %s", path, strerror(errno));
  }
}

static void replace(const char *from, const char *to) {
  if (host_rename(from, to)) {
    zx_error("cannot replace %s from %s: %s", to, from, strerror(errno));
  }
}

static void make_directory(const char *path) {
  if (host_mkdir(path, 0755) && errno != EEXIST) {
    zx_error("cannot create directory %s: %s", path, strerror(errno));
  }
}

static void make_directories(const char *path) {
  if (host_mkdirs(path)) {
    zx_error("cannot create directory %s: %s", path, strerror(errno));
  }
}

static const char *stage_path(Project *p, const char *name) {
  return package_path(&p->arena, p->stage, name);
}

static ZxValue object(Project *p) {
  return zx_object(&p->runtime, NULL, NULL, 0);
}

static void set(Project *p, ZxValue object, const char *key, ZxValue value) {
  zx_set(&p->runtime, object, zx_utf8(&p->runtime, key), value);
}

static const char *text(Project *p, ZxValue value, const char *field) {
  return package_string(&p->runtime, &p->arena, value, field);
}

static ZxValue get(Project *p, ZxValue object, const char *field) {
  return package_field(&p->runtime, object, field);
}

static const char *member(Project *p, ZxValue object, const char *field) {
  return text(p, get(p, object, field), field);
}

static void run(char *const argv[], FILE *input, const char *output,
                const char *label) {
  static const char *const tar_environment[] = {"TAR_OPTIONS", NULL};
  ZiranProcess process = {.argv = (const char *const *)argv,
                          .input = input,
                          .output_path = output,
                          .unset_environment =
                              !strcmp(argv[0], "tar") ? tar_environment : NULL};
  ZiranProcessResult result;
  if (ziran_process_run(&process, &result)) {
    zx_error("cannot start %s: %s", argv[0], strerror(errno));
  }
  free(result.output);
  if (result.status) {
    zx_error("%s failed: %s", argv[0], label);
  }
}

static void copy_transaction_file(Project *p, const char *name) {
  if (host_copy_tree(stage_path(p, name), package_path(&p->arena, p->transfer, name))) {
    zx_error("cannot copy package transaction %s: %s", name, strerror(errno));
  }
}

/* Final replacement must stay on the same volume as the checkout. */
static void prepare_transaction(Project *p) {
  if (host_same_mount(p->root, p->stage)) {
    p->transfer = p->stage;
    return;
  }
  char *parent = source_text(&p->arena, p->root, strlen(p->root));
  const char *writable = NULL;
  while (host_parent(parent) && host_same_mount(p->root, parent)) {
    if (host_writable_directory(parent)) {
      writable = parent;
      break;
    }
  }
  if (!writable) {
    zx_error("cannot stage package replacement on the project filesystem");
  }
  char *path = package_path(&p->arena, writable, ".ziran-commit.XXXXXX");
  if (host_temp_dir(path)) {
    zx_error("cannot prepare the package install transaction in %s: %s", writable,
             strerror(errno));
  }
  p->transfer = path;
}

static void registry_setup(Project *p) {
  const char *url = getenv("ZIRAN_REGISTRY");
  if (!url || !*url) {
    url = REGISTRY;
  }
  size_t length = strlen(url);
  while (length && url[length - 1] == '/') {
    length--;
  }
  if ((strncmp(url, "https://", 8) && strncmp(url, "http://", 7)) ||
      strpbrk(url, "?#@\r\n \t") || length <= (url[4] == 's' ? 8u : 7u)) {
    zx_error("ZIRAN_REGISTRY must be an HTTP(S) base URL");
  }
  p->registry = source_text(&p->arena, url, length);
  if (strcmp(p->registry, REGISTRY)) {
    return;
  }
  const char *token = getenv("ZIRAN_GITEA_TOKEN");
  if (!token || !*token) {
    char *base = host_config_home();
    if (base) {
      const char *path = package_path(&p->arena, base, "ziran/package-token");
      free(base);
      if (package_exists(path)) {
        size_t size;
        char *stored = package_read(&p->arena, path, &size);
        while (size && strchr(" \t\r\n", stored[size - 1])) {
          stored[--size] = 0;
        }
        token = stored + strspn(stored, " \t\r\n");
      }
    }
  }
  if (token && *token) {
    if (strpbrk(token, "\r\n")) {
      zx_error("invalid package registry token");
    }
    p->headers = host_tmpfile();
    if (!p->headers || fprintf(p->headers, "Authorization: token %s\n", token) < 0 ||
        fflush(p->headers)) {
      zx_error("cannot prepare registry credentials");
    }
  }
}

static int download(Project *p, const char *api_path, const char *dest,
                    int allow_missing) {
  const char *url = package_path(&p->arena, p->registry, api_path);
  /* Let large package transfers finish while they make progress. Abort if
     throughput stays below 1 KiB/s for 30 seconds, and bound connection setup. */
  char *args[30] = {"curl",
                    "-q",
                    "--globoff",
                    allow_missing ? "-sSL" : "-fsSL",
                    "--proto",
                    "=http,https",
                    "--proto-redir",
                    "=https",
                    "--retry",
                    "2",
                    "--connect-timeout",
                    "20",
                    "--speed-limit",
                    "1024",
                    "--speed-time",
                    "30",
                    "--user-agent",
                    USER_AGENT,
                    "--output",
                    (char *)dest};
  size_t count = 20;
  if (p->headers) {
    rewind(p->headers);
    args[count++] = "--header";
    args[count++] = "@-";
  }
  const char *status = allow_missing ? stage_path(p, "registry-status") : NULL;
  if (status) {
    args[count++] = "--write-out";
    args[count++] = "%{http_code}";
  }
  args[count++] = "--";
  args[count] = (char *)url;
  run(args, p->headers, status, api_path);
  if (!status) {
    return 1;
  }
  size_t length;
  const char *code = package_read(&p->arena, status, &length);
  if (length == 3 && !memcmp(code, "404", 3)) {
    return 0;
  }
  if (length != 3 || memcmp(code, "200", 3)) {
    zx_error("registry request failed for %s (HTTP %.3s)", api_path, code);
  }
  return 1;
}

static void fetch_file(Project *p, const char *name, const char *commit,
                       const char *filename, const char *dest) {
  const char *slug = package_slug(name);
  size_t size = strlen(name) + strlen(commit) + strlen(filename) + 40;
  char *api = source_alloc(&p->arena, size);
  snprintf(api, size, "api/packages/%.*s/generic/%s/%s/%s", (int)(slug - name - 1),
           name, slug, commit, filename);
  download(p, api, dest, 0);
}

static const char index_slug[] = "zx-index";

static ZxValue index_generation(Project *p, const char *owner, uint32_t generation) {
  char filename[64];
  snprintf(filename, sizeof filename, "generic/%s/%u/latest.json", index_slug,
           (unsigned)generation);
  const char *base = package_path(&p->arena, "api/packages", owner);
  const char *api = package_path(&p->arena, base, filename);
  const char *file = stage_path(p, "latest-index.json");
  if (!download(p, api, file, 1)) {
    return zx_void();
  }
  ZxValue index = package_json(&p->runtime, &p->arena, file);
  ZxValue format = get(p, index, "format"), number = get(p, index, "generation"),
          packages = get(p, index, "packages");
  if (format.type != ZX_NUMBER || format.number != 1 || number.type != ZX_NUMBER ||
      number.number != generation || packages.type != ZX_OBJECT) {
    zx_error("invalid latest index for %s generation %u", owner, (unsigned)generation);
  }
  for (size_t i = 0; i < packages.heap->length; i++) {
    const char *slug = text(p, packages.heap->keys[i], "latest package name");
    ZxValue pointer = packages.heap->items[i];
    ZxValue build = get(p, pointer, "build");
    if (!strspn(slug,
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") ||
        strspn(slug,
               "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") !=
            strlen(slug) ||
        !strcasecmp(slug, index_slug) ||
        !package_hex(member(p, pointer, "commit"), 40) ||
        !package_hex(member(p, pointer, "manifest_sha256"), 64) ||
        (build.type != ZX_VOID &&
         (build.type != ZX_STRING ||
          !package_hex(text(p, build, "index build"), 40)))) {
      zx_error("invalid latest pointer for %s/%s", owner, slug);
    }
  }
  return packages;
}

static ZxValue latest_index(Project *p, const char *owner) {
  ZxValue packages = index_generation(p, owner, 1);
  if (packages.type == ZX_VOID) {
    return object(p);
  }
  uint32_t lower = 1, upper = 2;
  /* A completed generation is immutable. Publication creates the next
     contiguous generation only after verifying the entire package cohort. */
  for (;;) {
    ZxValue candidate = index_generation(p, owner, upper);
    if (candidate.type == ZX_VOID) {
      break;
    }
    packages = candidate;
    if (upper == UINT32_MAX) {
      return packages;
    }
    lower = upper;
    upper = upper > UINT32_MAX / 2 ? UINT32_MAX : upper * 2;
  }
  while (upper - lower > 1) {
    uint32_t middle = lower + (upper - lower) / 2;
    ZxValue candidate = index_generation(p, owner, middle);
    if (candidate.type == ZX_VOID) {
      upper = middle;
    } else {
      lower = middle;
      packages = candidate;
    }
  }
  return packages;
}

static const char *latest(Project *p, const char *name, char digest[65]) {
  const char *slug = package_slug(name);
  const char *owner = source_text(&p->arena, name, (size_t)(slug - name - 1));
  if (p->latest_indexes.type == ZX_VOID) {
    p->latest_indexes = object(p);
  }
  ZxValue snapshot = get(p, p->latest_indexes, owner);
  if (snapshot.type == ZX_VOID) {
    snapshot = latest_index(p, owner);
    set(p, p->latest_indexes, owner, snapshot);
  }
  ZxValue pointer = get(p, snapshot, slug);
  if (pointer.type != ZX_OBJECT) {
    zx_error("no published latest version for %s", name);
  }
  memcpy(digest, member(p, pointer, "manifest_sha256"), 65);
  const char *commit = member(p, pointer, "commit");
  ZxValue build = get(p, pointer, "build");
  if (build.type == ZX_VOID) {
    return commit;
  }
  char *version = source_alloc(&p->arena, 82);
  snprintf(version, 82, "%s+%s", commit, text(p, build, "latest build"));
  return version;
}

static const char *publication_commit(Project *p, ZxValue manifest, const char *name) {
  ZxValue format = get(p, manifest, "format");
  ZxValue dirty = get(p, manifest, "dirty");
  const char *commit = member(p, manifest, "commit");
  if (format.type != ZX_NUMBER || format.number != 1 || dirty.type != ZX_BOOLEAN ||
      dirty.number || strcmp(name, member(p, manifest, "name")) ||
      !package_hex(commit, 40)) {
    zx_error("invalid registry manifest for %s", name);
  }
  return commit;
}

static void add_file(Project *p, ZxValue list, const char *file, ZxValue hash) {
  if (!package_subpath(file) || !strcmp(file, "manifest.json") ||
      !strcmp(file, "bundle.tar") || !package_hex(text(p, hash, "sha256"), 64) ||
      get(p, list, file).type != ZX_VOID) {
    zx_error("invalid or duplicate package file: %s", file);
  }
  set(p, list, file, hash);
}

static void fetch_entry(Project *p, const char *name, const char *commit,
                        const char *directory, ZxValue files, ZxValue entry,
                        const char *field, const char *hash_field,
                        const char *expected) {
  const char *file = member(p, entry, field);
  if (strcmp(file, expected)) {
    zx_error("unexpected %s filename for %s: %s", field, name, file);
  }
  ZxValue hash = get(p, entry, hash_field);
  add_file(p, files, file, hash);
  const char *dest = package_path(&p->arena, directory, file);
  fetch_file(p, name, commit, file, dest);
  package_verify(dest, text(p, hash, hash_field));
}

static void unpack_files(Project *p, const char *bundle, const char *directory,
                         ZxValue files, ZxValue list) {
  if (list.type == ZX_VOID) {
    return;
  }
  if (list.type != ZX_OBJECT || !bundle) {
    zx_error("invalid package bundle file list in %s", directory);
  }
  for (size_t i = 0; i < list.heap->length; i++) {
    const char *name = text(p, list.heap->keys[i], "bundle filename");
    ZxValue hash = list.heap->items[i];
    add_file(p, files, name, hash);
    char *path = package_path(&p->arena, directory, name);
    for (char *slash = path + strlen(directory) + 1; (slash = strchr(slash, '/'));
         slash++) {
      *slash = 0;
      make_directory(path);
      *slash = '/';
    }
    /* Tar writes only to stdout. The manifest supplies every destination path. */
    char *args[] = {"tar",    "--extract",    "--to-stdout", "--occurrence=1",
                    "--file", (char *)bundle, "--",          (char *)name,
                    NULL};
    run(args, NULL, path, name);
    package_verify(path, text(p, hash, "bundle SHA-256"));
  }
}

static void set_provider(Project *p, ZxValue record, ZxValue hosts, ZxValue files,
                         const char *kind, const char *name, const char *directory) {
  ZxValue field = get(p, hosts, kind);
  if (field.type == ZX_VOID || field.type == ZX_NULL) {
    return;
  }
  const char *descriptor = text(p, field, kind);
  if (get(p, files, descriptor).type != ZX_STRING) {
    zx_error("unlisted %s descriptor for %s: %s", kind, name, descriptor);
  }
  const char *slash = strrchr(descriptor, '/');
  const char *filename = !strcmp(kind, "native") ? "native.json" : "service.json";
  if (strcmp(slash ? slash + 1 : descriptor, filename)) {
    zx_error("invalid %s descriptor for %s: %s", kind, name, descriptor);
  }
  const char *provider = package_provider_name(&p->arena, name, descriptor);
  ZxValue config = package_json(&p->runtime, &p->arena,
                                package_path(&p->arena, directory, descriptor));
  if (config.type != ZX_OBJECT) {
    zx_error("invalid provider descriptor: %s", descriptor);
  }
  const char *key = "native_module";
  if (strcmp(kind, "native")) {
    ZxValue external = get(p, config, "external");
    if (external.type != ZX_VOID) {
      if (config.heap->length != 1 || external.type != ZX_BOOLEAN || !external.number ||
          get(p, hosts, "link_service").type != ZX_VOID) {
        zx_error("invalid external service contract: %s", descriptor);
      }
      key = "external_service";
    } else if (get(p, config, "c").type == ZX_OBJECT) {
      key = "c_service";
    } else {
      key = "host_service";
    }
  }
  ZxValue info = object(p);
  set(p, info, "name", zx_utf8(&p->runtime, provider));
  set(p, info, "descriptor", field);
  set(p, record, key, info);
}

/* An explicit [sources] repository supplies committed SDK inputs without a
   registry release. Read blobs at the locked revision, never the working tree.
   The installed snapshot keeps sibling package paths for relative C headers. */
static ZxValue install_source(Project *p, const char *name, const char *commit) {
  const char *relative = member(p, p->sources, name);
  if (!*relative || host_absolute(relative) || strpbrk(relative, "\r\n") ||
      !package_hex(commit, 40)) {
    zx_error("invalid [sources] repository or pin for %s", name);
  }
  char *repository = package_path(&p->arena, p->root, relative);
  const char *directory = package_path(&p->arena, stage_path(p, "next"), name);
  make_directories(directory);
  const char *listing = stage_path(p, "tree");
  char *tree[] = {"git", "-C", repository, "ls-tree", "-rz", (char *)commit, NULL};
  run(tree, NULL, listing, name);
  size_t length;
  char *bytes = package_read(&p->arena, listing, &length);
  ZxValue files = object(p), record = object(p);
  for (char *item = bytes; item < bytes + length; item += strlen(item) + 1) {
    char *tab = strchr(item, '\t');
    if (!tab ||
        (strncmp(item, "100644 blob ", 12) && strncmp(item, "100755 blob ", 12)) ||
        !package_subpath(tab + 1)) {
      zx_error("unsupported source package member in %s: %s", name, item);
    }
    const char *file = tab + 1;
    char *path = package_path(&p->arena, directory, file);
    make_directories(source_text(&p->arena, path, strrchr(path, '/') - path));
    char *id = source_text(&p->arena, item + 12, tab - item - 12);
    char *blob[] = {"git", "-C", repository, "cat-file", "blob", id, NULL};
    run(blob, NULL, path, file);
    size_t size;
    Arena scratch = {0};
    char *data = package_read(&scratch, path, &size);
    package_check_image(path, data, size);
    char digest[65];
    zx_sha256_hex(data, size, digest);
    source_free(&scratch);
    add_file(p, files, file, zx_utf8(&p->runtime, digest));
  }
  ZxValue manifest = package_link_manifest(&p->runtime, &p->arena, name, directory);
  ZxValue entries = get(p, manifest, "entries"), sources = object(p);
  if (entries.type != ZX_OBJECT) {
    zx_error("missing package entries for %s", name);
  }
  for (size_t i = 0; i < entries.heap->length; i++) {
    const char *key = text(p, entries.heap->keys[i], "entry name");
    ZxValue descriptor = entries.heap->items[i];
    if (!package_component(key, strlen(key)) ||
        get(p, files, member(p, descriptor, "source")).type != ZX_STRING) {
      zx_error("invalid source entry %s/%s", name, key);
    }
    ZxValue entry = object(p);
    set(p, entry, "source", get(p, descriptor, "source"));
    if (get(p, descriptor, "capability").type != ZX_VOID) {
      set(p, entry, "capability", get(p, descriptor, "capability"));
      const char *excluded = member(p, descriptor, "excludedSource");
      if (get(p, files, excluded).type != ZX_STRING) {
        zx_error("missing excludedSource for %s/%s", name, key);
      }
      set(p, entry, "excludedSource", get(p, descriptor, "excludedSource"));
    }
    set(p, sources, key, entry);
  }
  ZxValue assets = get(p, manifest, "assets"), resources = object(p);
  if (assets.type == ZX_ARRAY) {
    for (size_t i = 0; i < assets.heap->length; i++) {
      const char *file = text(p, assets.heap->items[i], "asset");
      add_file(p, resources, file, get(p, files, file));
    }
    set(p, record, "assets_files", resources);
  }
  ZxValue hosts = get(p, manifest, "hosts");
  set_provider(p, record, hosts, files, "native", name, directory);
  set_provider(p, record, hosts, files, "service", name, directory);
  set(p, record, "source", get(p, p->sources, name));
  set(p, record, "commit", zx_utf8(&p->runtime, commit));
  set(p, record, "manifest_sha256", get(p, files, "zx-package.json"));
  set(p, record, "entries", sources);
  set(p, record, "files", files);
  ZxValue deps = package_manifest_dependencies(&p->runtime, manifest, name),
          pinned = object(p);
  for (size_t i = 0; i < deps.heap->length; i++) {
    const char *key = text(p, deps.heap->keys[i], "source dependency");
    const char *version = text(p, deps.heap->items[i], "source version");
    if (!strcmp(version, "latest")) {
      ZxValue pin = get(p, p->requests, key);
      if (pin.type == ZX_STRING) {
        version = text(p, pin, "source pin");
      }
    }
    if (!package_hex(version, 40)) {
      zx_error("pin %s required by %s in [dependencies]", key, name);
    }
    ZxValue dep = object(p);
    set(p, dep, "commit", zx_utf8(&p->runtime, version));
    set(p, pinned, key, dep);
  }
  set(p, record, "dependencies", pinned);
  return record;
}

static ZxValue install_package(Project *p, const char *name, const char *version,
                               const char *expected_digest) {
  if (get(p, p->sources, name).type == ZX_STRING) {
    package_slug(name);
    return install_source(p, name, version);
  }
  /* Stage the complete publication before separating images and host inputs. */
  const char *slug = package_slug(name);
  const char *owner =
      package_path(&p->arena, stage_path(p, "next"),
                   source_text(&p->arena, name, (size_t)(slug - name - 1)));
  if (host_mkdir(owner, 0755) && errno != EEXIST) {
    zx_error("cannot stage %s: %s", name, strerror(errno));
  }
  const char *directory = package_path(&p->arena, owner, slug);
  if (host_mkdir(directory, 0755)) {
    zx_error("cannot stage %s: %s", name, strerror(errno));
  }
  const char *path = package_path(&p->arena, directory, "manifest.json");
  fetch_file(p, name, version, "manifest.json", path);
  size_t length;
  const char *bytes = package_read(&p->arena, path, &length);
  char digest[65];
  zx_sha256_hex(bytes, length, digest);
  if (expected_digest && strcmp(digest, expected_digest)) {
    zx_error("registry manifest SHA-256 differs from the lock for %s@%s", name, version);
  }
  ZxValue manifest =
      zx_json_parse(&p->runtime, zx_utf8_bytes(&p->runtime, bytes, length), 0);
  const char *plus = strchr(version, '+');
  size_t commit_length = plus ? (size_t)(plus - version) : strlen(version);
  const char *published = publication_commit(p, manifest, name);
  if (strlen(published) != commit_length || memcmp(version, published, commit_length)) {
    zx_error("registry manifest commit differs from %s@%s", name, version);
  }
  if (plus) {
    ZxValue toolchain = get(p, manifest, "toolchain");
    if (toolchain.type != ZX_OBJECT ||
        strcmp(plus + 1, member(p, toolchain, "commit"))) {
      zx_error("registry manifest build differs from %s@%s", name, version);
    }
  }
  package_check_format(&p->runtime, &p->arena, manifest, name);
  ZxValue files = object(p), record = object(p), entries = object(p);
  ZxValue exports = get(p, manifest, "entries");
  if (exports.type != ZX_OBJECT) {
    zx_error("invalid package entries for %s", name);
  }
  for (size_t i = 0; i < exports.heap->length; i++) {
    const char *key = text(p, exports.heap->keys[i], "entry name");
    if (!package_component(key, strlen(key))) {
      zx_error("invalid package entry: %s", key);
    }
    ZxValue entry = exports.heap->items[i], item = object(p);
    size_t size = strlen(key) + sizeof(".zx.d.ts");
    char *filename = source_alloc(&p->arena, size);
    snprintf(filename, size, "%s.zx", key);
    fetch_entry(p, name, version, directory, files, entry, "file", "sha256", filename);
    set(p, item, "file", get(p, entry, "file"));
    if (get(p, entry, "capability").type != ZX_VOID) {
      set(p, item, "capability", get(p, entry, "capability"));
      set(p, item, "excludedFile", get(p, entry, "excludedFile"));
    }
    if (get(p, entry, "interface").type != ZX_VOID) {
      snprintf(filename, size, "%s.zx.d.ts", key);
      fetch_entry(p, name, version, directory, files, entry, "interface",
                  "interface_sha256", filename);
      set(p, item, "interface", get(p, entry, "interface"));
    }
    set(p, entries, key, item);
  }
  const char *bundle_path = NULL;
  ZxValue bundle = get(p, manifest, "bundle");
  if (bundle.type != ZX_VOID) {
    const char *file = member(p, bundle, "file");
    if (strcmp(file, "bundle.tar")) {
      zx_error("invalid package bundle filename for %s", name);
    }
    bundle_path = stage_path(p, "bundle.tar");
    fetch_file(p, name, version, file, bundle_path);
    package_verify(bundle_path, member(p, bundle, "sha256"));
    set(p, record, "bundle", bundle);
  }
  ZxValue hosts = get(p, manifest, "hosts"), assets = get(p, manifest, "assets");
  ZxValue host_files = get(p, hosts, "files"), asset_files = get(p, assets, "files");
  unpack_files(p, bundle_path, directory, files, host_files);
  unpack_files(p, bundle_path, directory, files, asset_files);
  if (host_files.type != ZX_VOID) {
    set_provider(p, record, hosts, host_files, "native", name, directory);
    set_provider(p, record, hosts, host_files, "service", name, directory);
  }
  if (asset_files.type != ZX_VOID) {
    set(p, record, "assets_files", asset_files);
  }
  set(p, record, "commit",
      zx_utf8(&p->runtime, source_text(&p->arena, version, commit_length)));
  if (plus) {
    set(p, record, "build", zx_utf8(&p->runtime, plus + 1));
  }
  set(p, record, "manifest_sha256", zx_utf8(&p->runtime, digest));
  set(p, record, "entries", entries);
  set(p, record, "files", files);
  set(p, record, "dependencies",
      package_manifest_dependencies(&p->runtime, manifest, name));
  return record;
}

static int equal(Project *p, ZxValue first, ZxValue second) {
  if (first.type != second.type) {
    return 0;
  }
  if (first.type == ZX_STRING) {
    return first.heap->length == second.heap->length &&
           !memcmp(first.heap->text, second.heap->text,
                   first.heap->length * sizeof(uint16_t));
  }
  if (first.type == ZX_OBJECT) {
    if (first.heap->length != second.heap->length) {
      return 0;
    }
    for (size_t i = 0; i < first.heap->length; i++) {
      if (!equal(p, first.heap->items[i],
                 zx_get(&p->runtime, second, first.heap->keys[i]))) {
        return 0;
      }
    }
    return 1;
  }
  return first.number == second.number;
}

static void require_version(Project *p, const char *name, const char *commit,
                            const char *build, const char *parent) {
  ZxValue record = get(p, p->records, name);
  if (package_local_record(&p->runtime, record)) {
    zx_error("dependency conflict: %s requires %s@%s, which is linked locally and not "
             "published",
             parent, name, commit);
  }
  const char *selected = member(p, record, "commit");
  if (strlen(selected) != 40 || memcmp(selected, commit, 40)) {
    zx_error("dependency conflict: %s requires %s@%.40s but the project resolves %s@%s",
             parent, name, commit, name, selected);
  }
  if (build) {
    ZxValue selected_build = get(p, record, "build");
    if (selected_build.type == ZX_VOID ||
        strcmp(text(p, selected_build, "resolved build"), build)) {
      zx_error("dependency conflict: %s requires %s@%.40s+%s but the project resolves "
               "%s@%.40s%s%s",
               parent, name, commit, build, name, commit,
               selected_build.type == ZX_VOID ? "" : "+",
               selected_build.type == ZX_VOID ? ""
                                              : text(p, selected_build, "resolved build"));
    }
  }
}

/* A pinned bare commit whose bare publication is gone resolves to the
   published build of the same commit that the latest index records. [sources]
   pins stay bare: they name the local checkout's own commit. */
static const char *resolve_pinned_build(Project *p, const char *name,
                                        const char *commit) {
  if (strchr(commit, '+') || get(p, p->sources, name).type == ZX_STRING) {
    return NULL;
  }
  if (p->latest_indexes.type == ZX_VOID) {
    p->latest_indexes = object(p);
  }
  const char *slug = package_slug(name);
  const char *owner = source_text(&p->arena, name, (size_t)(slug - name - 1));
  ZxValue snapshot = get(p, p->latest_indexes, owner);
  if (snapshot.type == ZX_VOID) {
    snapshot = latest_index(p, owner);
    set(p, p->latest_indexes, owner, snapshot);
  }
  ZxValue pointer = get(p, snapshot, slug);
  if (pointer.type != ZX_OBJECT ||
      strcmp(member(p, pointer, "commit"), commit)) {
    return NULL;
  }
  ZxValue build = get(p, pointer, "build");
  if (build.type == ZX_VOID) {
    return NULL;
  }
  char *version = source_alloc(&p->arena, 82);
  snprintf(version, 82, "%s+%s", commit, text(p, build, "index build"));
  return version;
}

static void resolve(Project *p, const char *name, const char *selector,
                    const char *parent) {
  package_slug(name);
  char digest[65];
  int track_latest = !strcmp(selector, "latest");
  ZxValue prior = get(p, p->records, name);
  const char *link =
      package_link_path(&p->runtime, &p->arena, p->root, p->local_links, name);
  if (link) {
    if (!track_latest) {
      zx_error("%s requires %s@%s, which is linked locally and not published",
               parent ? parent : PACKAGE_MANIFEST, name, selector);
    }
    if (prior.type == ZX_VOID) {
      ZxValue manifest = package_link_manifest(&p->runtime, &p->arena, name, link);
      ZxValue dependencies = package_manifest_dependencies(&p->runtime, manifest, name);
      ZxValue record = object(p);
      set(p, record, "local", zx_boolean(1));
      set(p, record, "dependencies", dependencies);
      set(p, p->records, name, record);
      for (size_t i = 0; i < dependencies.heap->length; i++) {
        resolve(p, text(p, dependencies.heap->keys[i], "linked dependency"),
                text(p, dependencies.heap->items[i], "linked version"), name);
      }
    }
    return;
  }
  if (track_latest && get(p, p->sources, name).type == ZX_STRING) {
    zx_error("pin %s to an exact [dependencies] commit for [sources]", name);
  }
  const char *commit = track_latest ? latest(p, name, digest) : selector;
  if (!package_version(commit)) {
    zx_error("invalid published version for %s: %s", name, commit);
  }
  if (!track_latest) {
    const char *published_build = resolve_pinned_build(p, name, commit);
    if (published_build) {
      commit = published_build;
    }
  }
  if (prior.type == ZX_OBJECT) {
    const char *plus = strchr(commit, '+');
    require_version(p, name, commit, plus ? plus + 1 : NULL,
                    parent ? parent : PACKAGE_MANIFEST);
    if (track_latest && strcmp(digest, member(p, prior, "manifest_sha256"))) {
      zx_error("latest pointer and registry manifest differ for %s@%s", name, commit);
    }
    return;
  }
  ZxValue record = install_package(p, name, commit, track_latest ? digest : NULL);
  set(p, p->records, name, record);
  ZxValue dependencies = get(p, record, "dependencies");
  for (size_t i = 0; i < dependencies.heap->length; i++) {
    const char *dependency =
        text(p, dependencies.heap->keys[i], "published dependency");
    ZxValue required = dependencies.heap->items[i];
    const char *required_commit = member(p, required, "commit");
    ZxValue required_build = get(p, required, "build");
    const char *selector_version = required_commit;
    if (required_build.type != ZX_VOID) {
      selector_version = source_alloc(&p->arena, 82);
      snprintf((char *)selector_version, 82, "%s+%s", required_commit,
               text(p, required_build, "dependency build"));
    }
    resolve(p, dependency, selector_version, name);
  }
}

static char *write_json(Project *p, const char *path, ZxValue value) {
  ZxValue json = zx_json_stringify(&p->runtime, value);
  const char *compact = text(p, json, "JSON");
  size_t length = strlen(compact);
  if (length > (SIZE_MAX - 3) / 4) {
    zx_error("package JSON is too large");
  }
  /* Keep a top-level record on each line to make lock updates easy to review. */
  char *output = source_alloc(&p->arena, length * 4 + 3), *out = output;
  int depth = 0, string = 0;
  for (const char *at = compact; *at; at++) {
    *out++ = *at;
    if (string && *at == '\\' && at[1]) {
      *out++ = *++at;
    } else if (*at == '"') {
      string = !string;
    } else if (!string) {
      depth += (*at == '{' || *at == '[') - (*at == '}' || *at == ']');
      if ((depth == 1 && (*at == '{' || *at == ',')) ||
          (depth == 2 && (*at == '{' || *at == ','))) {
        *out++ = '\n';
        *out++ = ' ';
        *out++ = ' ';
      }
    }
  }
  *out++ = '\n';
  *out = 0;
  write_file(path, output, (size_t)(out - output));
  return output;
}

/* Only executable images are installed in the app. Platform build inputs and
   type metadata stay in the managed, lock-addressed project cache. */
static void cache_package_inputs(Project *p, const char *stamp) {
  const char *cache = package_snapshot_directory(&p->arena, p->root, stamp);
  for (size_t i = 0; i < p->records.heap->length; i++) {
    ZxValue record = p->records.heap->items[i];
    if (package_local_record(&p->runtime, record)) {
      continue;
    }
    const char *name = text(p, p->records.heap->keys[i], "package name");
    const char *source = package_path(&p->arena, stage_path(p, "next"), name);
    const char *destination = package_path(&p->arena, cache, name);
    make_directories(destination);
    if (get(p, record, "source").type != ZX_STRING) {
      replace(package_path(&p->arena, source, "manifest.json"),
              package_path(&p->arena, destination, "manifest.json"));
    }
    ZxValue files = get(p, record, "files");
    for (size_t j = 0; j < files.heap->length; j++) {
      const char *file = text(p, files.heap->keys[j], "filename");
      const char *extension = strrchr(file, '.');
      if (extension && !strcmp(extension, ".zx")) {
        const char *from = package_path(&p->arena, source, file);
        const char *to =
            package_image_path(&p->runtime, &p->arena, source, record, file);
        if (strcmp(from, to)) {
          replace(from, to);
        }
        continue;
      }
      const char *target = package_path(&p->arena, destination, file);
      const char *slash = strrchr(target, '/');
      make_directories(source_text(&p->arena, target, (size_t)(slash - target)));
      replace(package_path(&p->arena, source, file), target);
    }
  }
  if (host_prune_empty(stage_path(p, "next"))) {
    zx_error("cannot clean empty package folders: %s", strerror(errno));
  }
  /* A host-only dependency set still needs an install destination. */
  make_directory(stage_path(p, "next"));
}

static void install_tree(Project *p, const char *stamp, const char *lock, int update,
                         const char *new_links) {
  const char *next = package_path(&p->arena, p->transfer, "next");
  write_file(package_path(&p->arena, next, PACKAGE_STAMP), stamp, 64);
  p->modules = package_path(&p->arena, p->root, "modules");
  p->previous = package_path(&p->arena, p->transfer, "previous");
  if (package_exists(p->modules)) {
    HostFileInfo status;
    const char *marker = package_path(&p->arena, p->modules, PACKAGE_STAMP);
    if (host_stat(p->modules, 0, &status) || status.kind != HOST_DIRECTORY ||
        !package_exists(marker)) {
      zx_error("%s contains files outside Ziran package management; move it before "
               "installing",
               p->modules);
    }
    replace(p->modules, p->previous);
    p->saved = 1;
  }
  replace(next, p->modules);
  p->moved = 1;
  if (new_links) {
    p->links = package_path(&p->arena, p->root, PACKAGE_LINKS);
    p->previous_links = package_path(&p->arena, p->transfer, "previous-links");
    if (package_exists(p->links)) {
      replace(p->links, p->previous_links);
      p->saved_links = 1;
    }
    replace(new_links, p->links);
    p->moved_links = 1;
  }
  if (update) {
    replace(package_path(&p->arena, p->transfer, PACKAGE_LOCK), lock);
  }
  p->moved = p->saved = 0;
  p->moved_links = p->saved_links = 0;
}

static const char *write_links(Project *p, ZxValue links);

static void sync_project(Project *p, int update, ZxValue new_links,
                         const char *new_local) {
  const char *lock = package_path(&p->arena, p->root, PACKAGE_LOCK);
  HostLock *snapshot = new_local ? NULL : package_guard(p->root, 0);
  if (!update) {
    ZxValue records = package_lock(&p->runtime, &p->arena, lock);
    for (size_t i = 0; i < records.heap->length; i++) {
      if (package_local_record(&p->runtime, records.heap->items[i])) {
        zx_error("%s is linked locally and not published",
                 text(p, records.heap->keys[i], "package name"));
      }
    }
  }
  ZxValue requests = p->requests = package_requests(&p->runtime, &p->arena, p->root);
  ZxValue imports = package_map(&p->runtime, &p->arena, p->root, "imports");
  ZxValue globals = package_map(&p->runtime, &p->arena, p->root, "globals");
  p->sources = package_map(&p->runtime, &p->arena, p->root, "sources");
  ZxValue locked =
      update ? zx_void() : package_locked(&p->runtime, &p->arena, lock, requests);
  size_t previous_length = 0;
  const char *previous_lock =
      package_exists(lock) ? package_read(&p->arena, lock, &previous_length) : NULL;
  ZxValue old_links = package_links(&p->runtime, &p->arena, p->root);
  ZxValue links = new_local ? new_links : old_links;
  p->local_links = object(p);
  if (update && links.heap->length) {
    ZxValue prior = previous_lock
                        ? get(p, package_json(&p->runtime, &p->arena, lock), "packages")
                        : zx_void();
    ZxValue latest_selector = zx_utf8(&p->runtime, "latest");
    for (size_t i = 0; i < links.heap->length; i++) {
      const char *name = text(p, links.heap->keys[i], "linked package");
      if ((new_local && !strcmp(name, new_local)) ||
          package_local_record(&p->runtime, get(p, prior, name)) ||
          equal(p, get(p, requests, name), latest_selector)) {
        set(p, p->local_links, name, links.heap->items[i]);
      }
    }
  }
  host_unlock(snapshot);
  p->records = object(p);
  make_directory(stage_path(p, "next"));
  registry_setup(p);
  size_t length = previous_length;
  const char *lock_bytes = previous_lock;
  if (update) {
    for (size_t i = 0; i < requests.heap->length; i++) {
      resolve(p, text(p, requests.heap->keys[i], "package name"),
              text(p, requests.heap->items[i], "version"), NULL);
    }
    ZxValue result = object(p);
    set(p, result, "format", zx_number(PACKAGE_FORMAT));
    set(p, result, "dependencies", requests);
    if (imports.heap->length) {
      set(p, result, "imports", imports);
    }
    if (p->sources.heap->length) {
      set(p, result, "sources", p->sources);
    }
    if (globals.heap->length) {
      set(p, result, "globals", globals);
    }
    set(p, result, "packages", p->records);
    lock_bytes = write_json(p, stage_path(p, PACKAGE_LOCK), result);
    length = strlen(lock_bytes);
  } else {
    for (size_t i = 0; i < locked.heap->length; i++) {
      const char *name = text(p, locked.heap->keys[i], "locked package name");
      ZxValue expected = locked.heap->items[i];
      const char *commit = member(p, expected, "commit");
      if (!package_hex(commit, 40)) {
        zx_error("invalid locked version for %s: %s", name, commit);
      }
      ZxValue build = get(p, expected, "build");
      const char *lock_version = commit;
      if (build.type != ZX_VOID) {
        const char *build_text = text(p, build, "locked build");
        if (!package_hex(build_text, 40)) {
          zx_error("invalid locked build for %s: %s", name, build_text);
        }
        lock_version = source_alloc(&p->arena, 82);
        snprintf((char *)lock_version, 82, "%s+%s", commit, build_text);
      }
      ZxValue record =
          install_package(p, name, lock_version, member(p, expected, "manifest_sha256"));
      if (!equal(p, record, expected)) {
        zx_error(
            "locked metadata differs from published package %s@%s; run ziran update",
            name, lock_version);
      }
      set(p, p->records, name, record);
    }
    for (size_t i = 0; i < locked.heap->length; i++) {
      ZxValue dependencies = get(p, locked.heap->items[i], "dependencies");
      const char *parent = text(p, locked.heap->keys[i], "locked package name");
      for (size_t j = 0; j < dependencies.heap->length; j++) {
        ZxValue required = dependencies.heap->items[j];
        ZxValue build = get(p, required, "build");
        require_version(p, text(p, dependencies.heap->keys[j], "dependency name"),
                        member(p, required, "commit"),
                        build.type == ZX_VOID ? NULL : text(p, build, "dependency build"),
                        parent);
      }
    }
  }
  package_validate_imports(&p->runtime, &p->arena, p->root, imports, p->records,
                           links);
  package_validate_globals(&p->runtime, &p->arena, p->root, globals, p->records,
                           links);
  for (size_t i = 0; i < p->sources.heap->length; i++) {
    const char *name = text(p, p->sources.heap->keys[i], "source package");
    if (get(p, get(p, p->records, name), "source").type != ZX_STRING) {
      zx_error("unused or conflicting [sources] package: %s", name);
    }
  }
  char stamp[65];
  package_install_stamp(&p->arena, lock_bytes, length, stamp);
  cache_package_inputs(p, stamp);
  prepare_transaction(p);
  if (p->transfer != p->stage) {
    copy_transaction_file(p, "next");
    if (update) {
      copy_transaction_file(p, PACKAGE_LOCK);
    }
  }
  /* Publish the new snapshot only after the downloads and their checks finish.
     Keep the guard through rollback if any of the renames fail. */
  if (!new_local) {
    p->guard = package_guard(p->root, 1);
  }
  size_t current_length = 0;
  const char *current_lock =
      package_exists(lock) ? package_read(&p->arena, lock, &current_length) : NULL;
  if (!equal(p, requests, package_requests(&p->runtime, &p->arena, p->root)) ||
      !equal(p, imports, package_map(&p->runtime, &p->arena, p->root, "imports")) ||
      !equal(p, globals, package_map(&p->runtime, &p->arena, p->root, "globals")) ||
      !equal(p, p->sources, package_map(&p->runtime, &p->arena, p->root, "sources")) ||
      !!previous_lock != !!current_lock || previous_length != current_length ||
      (previous_lock && memcmp(previous_lock, current_lock, previous_length)) ||
      !equal(p, old_links, package_links(&p->runtime, &p->arena, p->root))) {
    zx_error("project package files changed during download; rerun ziran %s",
             update ? "update" : "install");
  }
  for (size_t i = 0; i < links.heap->length; i++) {
    const char *name = text(p, links.heap->keys[i], "linked package");
    if (get(p, p->records, name).type != ZX_OBJECT) {
      zx_error("local link for %s would be left unlocked; run ziran unlink %s", name,
               name);
    }
  }
  install_tree(p, stamp, lock, update, new_local ? write_links(p, links) : NULL);
  for (size_t i = 0; i < p->records.heap->length; i++) {
    if (package_local_record(&p->runtime, p->records.heap->items[i])) {
      continue;
    }
    ZxValue record = p->records.heap->items[i];
    ZxValue build = get(p, record, "build");
    printf("installed %s@%s%s%s\n", text(p, p->records.heap->keys[i], "package name"),
           member(p, record, "commit"), build.type == ZX_VOID ? "" : "+",
           build.type == ZX_VOID ? "" : text(p, build, "installed build"));
  }
  puts(update ? "Updated modules/ and " PACKAGE_LOCK
              : "Restored modules/ from " PACKAGE_LOCK);
}

static const char *write_links(Project *p, ZxValue links) {
  const char *dest = package_path(&p->arena, p->root, PACKAGE_LINKS);
  size_t length = 0;
  const char *current =
      package_exists(dest) ? package_read(&p->arena, dest, &length) : "";
  const char *end;
  const char *start = package_toml_table(current, "links", NULL, &end);
  if (!start) {
    start = end;
  }
  if (!links.heap->length && !*end && start == current) {
    return NULL;
  }
  const char *path = package_path(&p->arena, p->transfer, PACKAGE_LINKS);
  FILE *output = host_fopen(path, "wb");
  if (!output) {
    zx_error("cannot write %s: %s", path, strerror(errno));
  }
  fwrite(current, 1, (size_t)(start - current), output);
  if (links.heap->length) {
    if (start != current && start[-1] != '\n') {
      fputc('\n', output);
    }
    fputs("[links]\n", output);
    for (size_t i = 0; i < links.heap->length; i++) {
      const char *key = text(p, zx_json_stringify(&p->runtime, links.heap->keys[i]),
                             "quoted link package");
      const char *value = text(p, zx_json_stringify(&p->runtime, links.heap->items[i]),
                               "quoted link path");
      fprintf(output, "%s = %s\n", key, value);
    }
  }
  fputs(end, output);
  if (ferror(output) || fclose(output)) {
    zx_error("cannot finish writing %s: %s", path, strerror(errno));
  }
  return path;
}

static void link_package(Project *p, const char *name, const char *directory) {
  package_slug(name);
  ZxValue links = package_links(&p->runtime, &p->arena, p->root);
  ZxValue result = object(p);
  for (size_t i = 0; i < links.heap->length; i++) {
    const char *key = text(p, links.heap->keys[i], "linked package");
    if (strcmp(key, name)) {
      set(p, result, key, links.heap->items[i]);
    }
  }
  if (directory) {
    char *resolved = host_realpath(directory);
    if (!resolved || strpbrk(resolved, "\r\n")) {
      zx_error("cannot resolve local package directory: %s", directory);
    }
    package_link_manifest(&p->runtime, &p->arena, name, resolved);
    /* Store the link relative to the project root, climbing with ".." for
       sibling folders: a relocated workspace keeps its links working instead
       of reaching back into the machine's other checkouts. */
    char *root = host_realpath(p->root);
    if (!root) {
      zx_error("cannot resolve the project root: %s", p->root);
    }
    char *stored = NULL;
    size_t prefix = strlen(root);
    if (!strncmp(resolved, root, prefix) && resolved[prefix] == '/') {
      stored = source_alloc(&p->arena, strlen(resolved + prefix + 1) + 1);
      strcpy(stored, resolved + prefix + 1);
    } else if (host_root_length(root) == host_root_length(resolved) &&
               !strncmp(root, resolved, host_root_length(root))) {
      size_t common = 0;
      for (size_t i = 0; root[i] && resolved[i] && root[i] == resolved[i]; i++) {
        if (root[i] == '/') {
          common = i + 1;
        }
      }
      size_t parents = 0;
      for (const char *c = root + common; *c; c++) {
        if (*c == '/') {
          parents++;
        }
      }
      if (root[common]) {
        parents++;
      }
      stored = source_alloc(&p->arena, parents * 3 + strlen(resolved + common) + 1);
      stored[0] = 0;
      for (size_t i = 0; i < parents; i++) {
        strcat(stored, "../");
      }
      strcat(stored, resolved + common);
    }
    if (!stored || !stored[0]) {
      /* Different host roots cannot be relative; a link to the project
         itself is meaningless and stays absolute so the reader rejects it. */
      stored = source_alloc(&p->arena, strlen(resolved) + 1);
      strcpy(stored, resolved);
    }
    set(p, result, name, zx_utf8(&p->runtime, stored));
    free(root);
    free(resolved);
    const char *lock = package_path(&p->arena, p->root, PACKAGE_LOCK);
    ZxValue record = package_exists(lock)
                         ? get(p, package_lock(&p->runtime, &p->arena, lock), name)
                         : zx_void();
    if (record.type == ZX_VOID || package_local_record(&p->runtime, record)) {
      if (get(p, package_requests(&p->runtime, &p->arena, p->root), name).type !=
          ZX_STRING) {
        zx_error("add %s to [%s] in %s before linking", name, "dependencies",
                 PACKAGE_MANIFEST);
      }
      sync_project(p, 1, result, name);
      printf("Linked %s in %s\n", name, p->root);
      return;
    }
  }
  prepare_transaction(p);
  const char *temp = write_links(p, result);
  const char *dest = package_path(&p->arena, p->root, PACKAGE_LINKS);
  if (temp) {
    replace(temp, dest);
  } else if (host_unlink(dest) && errno != ENOENT) {
    zx_error("cannot remove %s: %s", dest, strerror(errno));
  }
  printf("%s %s in %s\n", directory ? "Linked" : "Unlinked", name, p->root);
}

int package_command(int argc, char **argv) {
  Project *p = &project;
  const char *command = argv[1];
  int link = !strcmp(command, "link"), unlinking = !strcmp(command, "unlink");
  if (argc != (link ? 4 : unlinking ? 3 : 2)) {
    zx_error("usage: ziran update | install | link PACKAGE DIRECTORY | unlink PACKAGE");
  }
  char *cwd = host_realpath(".");
  if (!cwd) {
    zx_error("cannot read the working directory");
  }
  atexit(cleanup);
  p->root = package_find_root(&p->arena, cwd);
  free(cwd);
  /* update, install, link and unlink manage a project manifest's dependency
     table; a package checkout is not one even though it grounds imports. */
  if (!p->root ||
      !package_exists(package_path(&p->arena, p->root, PACKAGE_MANIFEST))) {
    zx_error("no [dependencies] table found in a project %s", PACKAGE_MANIFEST);
  }
  const char *cache =
      package_path(&p->arena, package_project_cache(&p->arena, p->root), "packages");
  make_directories(cache);
  char *stage = package_path(&p->arena, cache, "download.XXXXXX");
  if (host_temp_dir(stage)) {
    zx_error("cannot stage packages in %s: %s", cache, strerror(errno));
  }
  p->stage = stage;
  if (link || unlinking) {
    p->guard = package_guard(p->root, 1);
    link_package(p, argv[2], link ? argv[3] : NULL);
  } else {
    sync_project(p, !strcmp(command, "update"), zx_void(), NULL);
  }
  return 0;
}
