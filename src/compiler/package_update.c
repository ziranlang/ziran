#define _GNU_SOURCE
#include "packages.h"
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define REGISTRY "https://git.waozi.xyz"
#define USER_AGENT                                                                     \
  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) "            \
  "Chrome/131.0 Safari/537.36"

typedef struct {
  Arena arena;
  ZxRuntime runtime;
  const char *root, *registry, *stage, *modules, *previous;
  FILE *headers;
  ZxValue records;
  int moved, saved;
} Project;

static Project project;

static int remove_member(const char *path, const struct stat *status, int type,
                         struct FTW *info) {
  (void)status;
  (void)type;
  (void)info;
  return remove(path);
}

static void cleanup(void) {
  if (project.moved &&
      rename(project.modules, package_path(&project.arena, project.stage, "failed"))) {
    fprintf(stderr, "ziran: failed to roll back %s: %s\n", project.modules,
            strerror(errno));
    return;
  }
  if (project.saved && rename(project.previous, project.modules)) {
    fprintf(stderr, "ziran: previous installation is at %s\n", project.previous);
    return;
  }
  if (project.stage && nftw(project.stage, remove_member, 16, FTW_DEPTH | FTW_PHYS)) {
    fprintf(stderr, "ziran: cannot remove staging directory %s\n", project.stage);
  }
  if (project.headers) {
    fclose(project.headers);
  }
  zx_dispose(&project.runtime);
  source_free(&project.arena);
}

static void write_file(const char *path, const char *data, size_t size) {
  FILE *out = fopen(path, "wb");
  if (!out || fwrite(data, 1, size, out) != size || fclose(out)) {
    zx_error("cannot write %s: %s", path, strerror(errno));
  }
}

static void replace(const char *from, const char *to) {
  if (rename(from, to)) {
    zx_error("cannot replace %s: %s", to, strerror(errno));
  }
}

static void make_directory(const char *path) {
  if (mkdir(path, 0755) && errno != EEXIST) {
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
  pid_t child = fork();
  if (child < 0) {
    zx_error("cannot start %s: %s", argv[0], strerror(errno));
  }
  if (!child) {
    if (input && dup2(fileno(input), STDIN_FILENO) < 0) {
      _exit(126);
    }
    if (output) {
      int fd = open(output, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
      if (fd < 0 || dup2(fd, STDOUT_FILENO) < 0) {
        _exit(126);
      }
    }
    if (!strcmp(argv[0], "tar")) {
      unsetenv("TAR_OPTIONS");
    }
    execvp(argv[0], argv);
    _exit(127);
  }
  int status;
  pid_t waited;
  do {
    waited = waitpid(child, &status, 0);
  } while (waited < 0 && errno == EINTR);
  if (waited < 0 || !WIFEXITED(status) || WEXITSTATUS(status)) {
    zx_error("%s failed: %s", argv[0], label);
  }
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
    const char *base = getenv("XDG_CONFIG_HOME");
    if (!base || !*base) {
      const char *home = getenv("HOME");
      base = home && *home ? package_path(&p->arena, home, ".config") : NULL;
    }
    if (base) {
      const char *path = package_path(&p->arena, base, "ziran/package-token");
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
    p->headers = tmpfile();
    if (!p->headers || fcntl(fileno(p->headers), F_SETFD, FD_CLOEXEC) ||
        fprintf(p->headers, "Authorization: token %s\n", token) < 0 ||
        fflush(p->headers)) {
      zx_error("cannot prepare registry credentials");
    }
  }
}

static void download(Project *p, const char *api_path, const char *dest) {
  const char *url = package_path(&p->arena, p->registry, api_path);
  char *args[24] = {"curl",         "-q",          "--globoff",     "-fsSL",
                    "--proto",      "=http,https", "--proto-redir", "=https",
                    "--retry",      "2",           "--max-time",    "60",
                    "--user-agent", USER_AGENT,    "--output",      (char *)dest};
  size_t count = 16;
  if (p->headers) {
    rewind(p->headers);
    args[count++] = "--header";
    args[count++] = "@-";
  }
  args[count++] = "--";
  args[count] = (char *)url;
  run(args, p->headers, NULL, api_path);
}

static void fetch_file(Project *p, const char *name, const char *commit,
                       const char *filename, const char *dest) {
  const char *slug = package_slug(name);
  size_t size = strlen(slug) + strlen(commit) + strlen(filename) + 40;
  char *api = source_alloc(&p->arena, size);
  snprintf(api, size, "api/packages/ziran/generic/%s/%s/%s", slug, commit, filename);
  download(p, api, dest);
}

static ZxValue latest(Project *p, const char *name, char digest[65]) {
  const char *slug = package_slug(name);
  size_t size =
      strlen(slug) + sizeof("api/v1/repos/ziran//contents/latest.json?ref=zx-packages");
  char *api = source_alloc(&p->arena, size);
  snprintf(api, size, "api/v1/repos/ziran/%s/contents/latest.json?ref=zx-packages",
           slug);
  const char *pointer = stage_path(p, "latest.json");
  download(p, api, pointer);
  ZxValue contents = package_json(&p->runtime, &p->arena, pointer);
  if (strcmp(member(p, contents, "type"), "file") ||
      strcmp(member(p, contents, "encoding"), "base64")) {
    zx_error("invalid latest.json record for %s", name);
  }
  const char *input = member(p, contents, "content");
  const char *alphabet =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  char *decoded = source_alloc(&p->arena, strlen(input) + 1);
  unsigned bits = 0, value = 0;
  size_t length = 0;
  for (const char *at = input; *at; at++) {
    if (strchr("\r\n \t", *at)) {
      continue;
    }
    if (*at == '=') {
      break;
    }
    const char *digit = strchr(alphabet, *at);
    if (!digit) {
      zx_error("invalid base64 latest pointer for %s", name);
    }
    value = (value << 6) | (unsigned)(digit - alphabet);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      decoded[length++] = (char)(value >> bits);
    }
  }
  zx_sha256_hex(decoded, length, digest);
  return zx_json_parse(&p->runtime, zx_utf8_bytes(&p->runtime, decoded, length), 0);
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
    ZxValue link = get(p, hosts, "link_service");
    if (get(p, config, "c").type == ZX_OBJECT) {
      key = "c_service";
    } else if (link.type == ZX_BOOLEAN && link.number) {
      key = "host_service";
    } else {
      return;
    }
  }
  ZxValue info = object(p);
  set(p, info, "name", zx_utf8(&p->runtime, provider));
  set(p, info, "descriptor", field);
  set(p, record, key, info);
}

static ZxValue install_package(Project *p, const char *name, const char *commit,
                               const char *expected_digest) {
  const char *directory =
      package_path(&p->arena, stage_path(p, "next"), package_slug(name));
  make_directory(directory);
  const char *path = package_path(&p->arena, directory, "manifest.json");
  fetch_file(p, name, commit, "manifest.json", path);
  size_t length;
  const char *bytes = package_read(&p->arena, path, &length);
  char digest[65];
  zx_sha256_hex(bytes, length, digest);
  if (expected_digest && strcmp(digest, expected_digest)) {
    zx_error("registry manifest SHA-256 differs from the lock for %s@%s", name, commit);
  }
  ZxValue manifest =
      zx_json_parse(&p->runtime, zx_utf8_bytes(&p->runtime, bytes, length), 0);
  if (strcmp(commit, publication_commit(p, manifest, name))) {
    zx_error("registry manifest commit differs from %s@%s", name, commit);
  }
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
    fetch_entry(p, name, commit, directory, files, entry, "file", "sha256", filename);
    set(p, item, "file", get(p, entry, "file"));
    if (get(p, entry, "interface").type != ZX_VOID) {
      snprintf(filename, size, "%s.zx.d.ts", key);
      fetch_entry(p, name, commit, directory, files, entry, "interface",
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
    fetch_file(p, name, commit, file, bundle_path);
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
  set(p, record, "commit", zx_utf8(&p->runtime, commit));
  set(p, record, "manifest_sha256", zx_utf8(&p->runtime, digest));
  set(p, record, "entries", entries);
  set(p, record, "files", files);
  ZxValue dependencies = get(p, manifest, "dependencies");
  if (dependencies.type != ZX_OBJECT) {
    zx_error("invalid published dependencies for %s", name);
  }
  set(p, record, "dependencies", dependencies);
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
                            const char *parent) {
  const char *selected = member(p, get(p, p->records, name), "commit");
  if (strcmp(selected, commit)) {
    zx_error("dependency conflict: %s requires %s@%s but the project resolves %s@%s",
             parent, name, commit, name, selected);
  }
}

static void resolve(Project *p, const char *name, const char *selector,
                    const char *parent) {
  char digest[65];
  int track_latest = !strcmp(selector, "latest");
  const char *commit =
      track_latest ? publication_commit(p, latest(p, name, digest), name) : selector;
  if (!package_hex(commit, 40)) {
    zx_error("invalid published version for %s: %s", name, commit);
  }
  ZxValue prior = get(p, p->records, name);
  if (prior.type == ZX_OBJECT) {
    require_version(p, name, commit, parent ? parent : PACKAGE_MANIFEST);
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
    resolve(p, dependency, member(p, dependencies.heap->items[i], "commit"), name);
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

static void install_tree(Project *p, const char *stamp, const char *lock, int update) {
  const char *next = stage_path(p, "next");
  write_file(package_path(&p->arena, next, PACKAGE_STAMP), stamp, 64);
  p->modules = package_path(&p->arena, p->root, "modules");
  p->previous = stage_path(p, "previous");
  if (package_exists(p->modules)) {
    struct stat status;
    const char *marker = package_path(&p->arena, p->modules, PACKAGE_STAMP);
    if (lstat(p->modules, &status) || !S_ISDIR(status.st_mode) ||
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
  if (update) {
    replace(stage_path(p, PACKAGE_LOCK), lock);
  }
  p->moved = p->saved = 0;
}

static void sync_project(Project *p, int update) {
  const char *lock = package_path(&p->arena, p->root, PACKAGE_LOCK);
  ZxValue requests = package_requests(&p->runtime, &p->arena, p->root);
  p->records = object(p);
  make_directory(stage_path(p, "next"));
  registry_setup(p);
  size_t length;
  const char *lock_bytes;
  if (update) {
    for (size_t i = 0; i < requests.heap->length; i++) {
      resolve(p, text(p, requests.heap->keys[i], "package name"),
              text(p, requests.heap->items[i], "version"), NULL);
    }
    ZxValue result = object(p);
    set(p, result, "format", zx_number(PACKAGE_FORMAT));
    set(p, result, "dependencies", requests);
    set(p, result, "packages", p->records);
    lock_bytes = write_json(p, stage_path(p, PACKAGE_LOCK), result);
    length = strlen(lock_bytes);
  } else {
    ZxValue locked = package_locked(&p->runtime, &p->arena, lock, requests);
    lock_bytes = package_read(&p->arena, lock, &length);
    for (size_t i = 0; i < locked.heap->length; i++) {
      const char *name = text(p, locked.heap->keys[i], "locked package name");
      ZxValue expected = locked.heap->items[i];
      const char *commit = member(p, expected, "commit");
      if (!package_hex(commit, 40)) {
        zx_error("invalid locked version for %s: %s", name, commit);
      }
      ZxValue record =
          install_package(p, name, commit, member(p, expected, "manifest_sha256"));
      if (!equal(p, record, expected)) {
        zx_error(
            "locked metadata differs from published package %s@%s; run ziran update",
            name, commit);
      }
      set(p, p->records, name, record);
    }
    for (size_t i = 0; i < locked.heap->length; i++) {
      ZxValue dependencies = get(p, locked.heap->items[i], "dependencies");
      const char *parent = text(p, locked.heap->keys[i], "locked package name");
      for (size_t j = 0; j < dependencies.heap->length; j++) {
        require_version(p, text(p, dependencies.heap->keys[j], "dependency name"),
                        member(p, dependencies.heap->items[j], "commit"), parent);
      }
    }
  }
  ZxValue links = package_links(&p->runtime, &p->arena, p->root);
  for (size_t i = 0; i < links.heap->length; i++) {
    const char *name = text(p, links.heap->keys[i], "linked package");
    if (get(p, p->records, name).type != ZX_OBJECT) {
      zx_error("local link for %s would be left unlocked; run ziran unlink %s", name,
               name);
    }
  }
  char stamp[65];
  zx_sha256_hex(lock_bytes, length, stamp);
  install_tree(p, stamp, lock, update);
  for (size_t i = 0; i < p->records.heap->length; i++) {
    printf("installed %s@%s\n", text(p, p->records.heap->keys[i], "package name"),
           member(p, p->records.heap->items[i], "commit"));
  }
  puts(update ? "Updated modules/ and ziran-packages.lock"
              : "Restored modules/ from ziran-packages.lock");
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
    ZxValue records = package_lock(&p->runtime, &p->arena,
                                   package_path(&p->arena, p->root, PACKAGE_LOCK));
    if (get(p, records, name).type != ZX_OBJECT) {
      zx_error("add %s to %s and run ziran update before linking", name,
               PACKAGE_MANIFEST);
    }
    char *resolved = realpath(directory, NULL);
    if (!resolved || strpbrk(resolved, "\r\n")) {
      zx_error("cannot resolve local package directory: %s", directory);
    }
    ZxValue manifest = package_json(
        &p->runtime, &p->arena, package_path(&p->arena, resolved, "zx-package.json"));
    if (strcmp(name, member(p, manifest, "name"))) {
      zx_error("local directory %s declares a different package", resolved);
    }
    set(p, result, name, zx_utf8(&p->runtime, resolved));
    free(resolved);
  }
  const char *dest = package_path(&p->arena, p->root, PACKAGE_LINKS);
  if (result.heap->length) {
    const char *path = stage_path(p, PACKAGE_LINKS);
    write_json(p, path, result);
    replace(path, dest);
  } else if (unlink(dest) && errno != ENOENT) {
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
  char *cwd = getcwd(NULL, 0);
  if (!cwd) {
    zx_error("cannot read the working directory");
  }
  atexit(cleanup);
  p->root = package_find_root(&p->arena, cwd);
  free(cwd);
  if (!p->root) {
    zx_error("no %s found in this directory or its parents", PACKAGE_MANIFEST);
  }
  package_guard(p->root, 1); /* Held until process exit, including rollback. */
  char *stage = package_path(&p->arena, p->root, ".ziran-packages.XXXXXX");
  if (!mkdtemp(stage)) {
    zx_error("cannot stage packages in %s: %s", p->root, strerror(errno));
  }
  p->stage = stage;
  if (link || unlinking) {
    link_package(p, argv[2], link ? argv[3] : NULL);
  } else {
    sync_project(p, !strcmp(command, "update"));
  }
  return 0;
}
