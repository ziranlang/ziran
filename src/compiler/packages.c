#define _GNU_SOURCE
#include "packages.h"
#include "distribution.h"
#include "../zx/image.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>

ZxValue package_field(ZxRuntime *runtime, ZxValue object, const char *name) {
  return object.type == ZX_OBJECT ? zx_get(runtime, object, zx_utf8(runtime, name))
                                  : zx_void();
}

char *package_string(ZxRuntime *runtime, Arena *arena, ZxValue value,
                     const char *field) {
  if (value.type != ZX_STRING) {
    zx_error("invalid package field: %s", field);
  }
  size_t length;
  char *text = zx_to_utf8_bytes(runtime, value, &length);
  if (memchr(text, 0, length)) {
    zx_error("unexpected null byte in package field: %s", field);
  }
  char *result = source_text(arena, text, length);
  free(text);
  return result;
}

int package_component(const char *text, size_t length) {
  return length &&
         strspn(text,
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") >=
             length;
}

const char *package_slug(const char *name) {
  const char *const allowed = "abcdefghijklmnopqrstuvwxyz0123456789_-";
  size_t owner = strspn(name, allowed);
  if (!owner || name[owner] != '/' || !name[owner + 1] ||
      strspn(name + owner + 1, allowed) != strlen(name + owner + 1)) {
    zx_error("invalid package name (expected owner/package): %s", name);
  }
  return name + owner + 1;
}

int package_subpath(const char *path) {
  for (const char *part = path;;) {
    const char *slash = strchr(part, '/');
    size_t length = slash ? (size_t)(slash - part) : strlen(part);
    if (!length || (length == 1 && part[0] == '.') ||
        (length == 2 && !memcmp(part, "..", 2)) ||
        strspn(part,
               "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-+@") <
            length) {
      return 0;
    }
    if (!slash) {
      return 1;
    }
    part = slash + 1;
  }
}

/* A stored local link is relative to the project root. Unlike manifest
   source fields it may climb out of the project with ".." to reach sibling
   folders of the same workspace, so a relocated workspace keeps its links
   instead of reaching back into the machine's other checkouts. */
static int link_subpath(const char *path) {
  if (!path[0] || path[0] == '/') {
    return 0;
  }
  for (const char *part = path;;) {
    const char *slash = strchr(part, '/');
    size_t length = slash ? (size_t)(slash - part) : strlen(part);
    if (!length || (length == 1 && part[0] == '.') ||
        strspn(part,
               "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-+@") <
            length) {
      return 0;
    }
    if (!slash) {
      return 1;
    }
    part = slash + 1;
  }
}

int package_hex(const char *text, size_t length) {
  return strlen(text) == length && strspn(text, "0123456789abcdef") == length;
}

/* A published version is a full module commit, optionally qualified with
   the toolchain commit that produced one immutable build:
   "<commit>" or "<commit>+<toolchain>". */
int package_version(const char *text) {
  size_t length = strlen(text);
  if (length == 40) {
    return package_hex(text, 40);
  }
  return length == 81 && text[40] == '+' && package_hex(text, 40) &&
         package_hex(text + 41, 40);
}

char *package_path(Arena *arena, const char *directory, const char *name) {
  size_t size = strlen(directory) + strlen(name) + 2;
  char *path = source_alloc(arena, size);
  snprintf(path, size, "%s%s%s", directory,
           *directory && directory[strlen(directory) - 1] == '/' ? "" : "/", name);
  return path;
}

static const char *package_map_file(const char *path, size_t *length) {
  const char *bytes = host_map_regular(path, length);
  if (!bytes) {
    zx_error("missing or invalid package file: %s; run ziran install", path);
  }
  return bytes;
}

char *package_read(Arena *arena, const char *path, size_t *length) {
  const char *view = package_map_file(path, length);
  char *bytes = source_text(arena, view, *length);
  host_unmap(view, *length);
  return bytes;
}

void package_check_image(const char *path, const char *bytes, size_t length) {
  const char *ext = strrchr(path, '.');
  if (ext && !strcmp(ext, ".zx") && !zx_image_is_current(bytes, length)) {
    zx_error("invalid " ZX_IMAGE_MAGIC " package image header: %s", path);
  }
}

static void verify_bytes(const char *path, const char *bytes, size_t length,
                         const char *expected) {
  char actual[65];
  zx_sha256_hex(bytes, length, actual);
  if (!package_hex(expected, 64) || strcmp(expected, actual)) {
    zx_error("SHA-256 mismatch for %s; run ziran install to restore local files", path);
  }
  package_check_image(path, bytes, length);
}

char *package_verified(Arena *arena, const char *path, const char *expected,
                       size_t *length) {
  char *bytes = package_read(arena, path, length);
  verify_bytes(path, bytes, *length, expected);
  return bytes;
}

void package_verify(const char *path, const char *expected) {
  size_t length;
  const char *bytes = package_map_file(path, &length);
  verify_bytes(path, bytes, length, expected);
  host_unmap(bytes, length);
}

int package_exists(const char *path) {
  HostFileInfo status;
  return !host_stat(path, 0, &status);
}

static const char *horizontal_space(const char *text) {
  return text + strspn(text, " \t\r");
}

const char *package_toml_table(const char *text, const char *name, const char **body,
                               const char **end) {
  const char *start = NULL;
  size_t length = strlen(name);
  while (*text) {
    const char *line = text;
    const char *newline = strchr(line, '\n');
    text = newline ? newline + 1 : line + strlen(line);
    const char *key = horizontal_space(line);
    if (*key++ != '[' || *key == '\n') {
      continue;
    }
    key = horizontal_space(key);
    char quote = *key == '"' || *key == '\'' ? *key++ : 0;
    const char *tail =
        key + strcspn(key, quote ? (quote == '"' ? "\"\n" : "'\n") : " \t\r\n]");
    const char *close = horizontal_space(tail + (quote && *tail == quote));
    if (start) {
      if (end) {
        *end = line;
      }
      return start;
    }
    if ((size_t)(tail - key) == length && !memcmp(key, name, length) && *close == ']' &&
        (!quote || *tail == quote)) {
      close = horizontal_space(close + 1);
      if (!*close || *close == '\n' || *close == '#') {
        if (body) {
          *body = text;
        }
        start = line;
      }
    }
  }
  if (end) {
    *end = text;
  }
  return start;
}

char *package_find_root(Arena *arena, const char *directory) {
  char *root = source_text(arena, directory, strlen(directory));
  for (;;) {
    const char *manifest = package_path(arena, root, PACKAGE_MANIFEST);
    if (package_exists(manifest)) {
      size_t length;
      const char *text = package_read(arena, manifest, &length);
      return package_toml_table(text, "dependencies", NULL, NULL) ||
                     package_exists(package_path(arena, root, PACKAGE_LOCK))
                 ? root
                 : NULL;
    }
    /* A package checkout compiles its own entries as a project: the package
       manifest grounds name imports, and its dependencies resolve against
       the sibling checkouts beside it in the same repository. */
    if (package_exists(package_path(arena, root, PACKAGE_ROOT_MANIFEST))) {
      return root;
    }
    if (!host_parent(root)) {
      return NULL;
    }
  }
}

char *package_project_cache(Arena *arena, const char *root) {
  char *base = host_cache_home();
  if (!base) {
    zx_error("cannot determine the user cache directory");
  }
  char digest[65];
  zx_sha256_hex(root, strlen(root), digest);
  char *projects = package_path(arena, base, "ziran/projects");
  free(base);
  return package_path(arena, projects, digest);
}

HostLock *package_guard(const char *root, int exclusive) {
  HostLock *lock = host_lock(root, 1, exclusive);
  if (!lock) {
    zx_error("cannot lock package project: %s", root);
  }
  return lock;
}

ZxValue package_json(ZxRuntime *runtime, Arena *arena, const char *path) {
  size_t length;
  char *bytes = package_read(arena, path, &length);
  return zx_json_parse(runtime, zx_utf8_bytes(runtime, bytes, length), 0);
}

void package_check_format(ZxRuntime *r, Arena *arena, ZxValue manifest,
                          const char *name) {
  ZxValue format = package_field(r, manifest, "imageFormat");
  if (format.type == ZX_VOID) {
    return;
  }
  ZxValue entries = package_field(r, manifest, "entries");
  if (entries.type != ZX_OBJECT || !entries.heap->length || format.type != ZX_STRING ||
      strcmp(package_string(r, arena, format, "imageFormat"), ZX_IMAGE_MAGIC)) {
    zx_error("%s: imageFormat requires public entries and must be " ZX_IMAGE_MAGIC,
             name);
  }
}

ZxValue package_manifest_dependencies(ZxRuntime *r, ZxValue manifest,
                                      const char *name) {
  ZxValue dependencies = package_field(r, manifest, "dependencies");
  if (dependencies.type == ZX_VOID) {
    return zx_object(r, NULL, NULL, 0);
  }
  if (dependencies.type != ZX_OBJECT) {
    zx_error("invalid dependencies for package %s", name);
  }
  return dependencies;
}

static ZxValue toml_string(ZxRuntime *runtime, const char **cursor, const char *path) {
  const char *start = horizontal_space(*cursor), *tail = start;
  char quote = *tail++;
  if (quote != '"' && quote != '\'') {
    zx_error("expected a quoted package key or value in %s", path);
  }
  while (*tail && *tail != '\n' && *tail != quote) {
    if (*tail == '\\' && quote == '"' && tail[1] && tail[1] != '\n') {
      tail++;
    }
    tail++;
  }
  if (*tail != quote) {
    zx_error("unterminated package key or value in %s", path);
  }
  *cursor = horizontal_space(tail + 1);
  if (quote == '\'') {
    return zx_utf8_bytes(runtime, start + 1, (size_t)(tail - start - 1));
  }
  ZxValue value = zx_json_parse(
      runtime, zx_utf8_bytes(runtime, start, (size_t)(tail - start + 1)), 0);
  if (value.type != ZX_STRING) {
    zx_error("invalid quoted package key or value in %s", path);
  }
  return value;
}

static int bare_key_character(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
         c == '_' || c == '-';
}

/* A key is quoted, or bare letters, digits, '_' and '-' as in TOML. */
static ZxValue toml_key(ZxRuntime *runtime, const char **cursor, const char *path) {
  const char *start = horizontal_space(*cursor), *tail = start;
  if (!bare_key_character(*tail)) {
    return toml_string(runtime, cursor, path);
  }
  while (bare_key_character(*tail)) {
    tail++;
  }
  *cursor = horizontal_space(tail);
  return zx_utf8_bytes(runtime, start, (size_t)(tail - start));
}

static ZxValue read_table(ZxRuntime *runtime, Arena *arena, const char *path,
                          const char *table, int required, const char *field) {
  ZxValue values = zx_object(runtime, NULL, NULL, 0);
  size_t length;
  const char *text = package_read(arena, path, &length), *body, *end;
  if (!package_toml_table(text, table, &body, &end)) {
    if (required) {
      zx_error("%s requires a [%s] table", path, table);
    }
    return values;
  }
  if (package_toml_table(end, table, NULL, NULL)) {
    zx_error("duplicate [%s] table in %s", table, path);
  }
  while (body < end) {
    const char *line = horizontal_space(body);
    const char *newline = strchr(body, '\n');
    body = newline ? newline + 1 : end;
    if (!*line || *line == '\n' || *line == '#') {
      continue;
    }
    ZxValue key = toml_key(runtime, &line, path);
    if (*line++ != '=') {
      zx_error("expected '=' after a package name in %s", path);
    }
    // [app] and [package] also contain non-string metadata such as api and ui.
    if (field && strcmp(package_string(runtime, arena, key, "key"), field)) {
      continue;
    }
    ZxValue value = toml_string(runtime, &line, path);
    if ((*line && *line != '\n' && *line != '#') ||
        zx_get(runtime, values, key).type != ZX_VOID) {
      zx_error("invalid or duplicate [%s] assignment for %s in %s", table,
               package_string(runtime, arena, key, "key"), path);
    }
    zx_set(runtime, values, key, value);
  }
  return values;
}

static ZxValue package_toml(ZxRuntime *runtime, Arena *arena, const char *path,
                            const char *table, int required) {
  return read_table(runtime, arena, path, table, required, NULL);
}

ZxValue package_map(ZxRuntime *r, Arena *arena, const char *root, const char *table) {
  return package_toml(r, arena, package_path(arena, root, PACKAGE_MANIFEST), table, 0);
}

static void validate_requests(ZxRuntime *runtime, Arena *arena, ZxValue requests) {
  if (requests.type != ZX_OBJECT) {
    zx_error("invalid package dependencies");
  }
  for (size_t i = 0; i < requests.heap->length; i++) {
    package_slug(
        package_string(runtime, arena, requests.heap->keys[i], "dependency name"));
    const char *version =
        package_string(runtime, arena, requests.heap->items[i], "version");
    if (strcmp(version, "latest") && !package_version(version)) {
      zx_error("package version must be latest, a full published Git commit,"
               " or a build-qualified commit (<commit>+<build>): %s",
               version);
    }
  }
}

ZxValue package_requests(ZxRuntime *runtime, Arena *arena, const char *root) {
  ZxValue requests = package_toml(
      runtime, arena, package_path(arena, root, PACKAGE_MANIFEST), "dependencies", 1);
  validate_requests(runtime, arena, requests);
  return requests;
}

ZxValue package_android_entries(ZxRuntime *runtime, Arena *arena, const char *lock) {
  if (!lock) {
    return zx_void();
  }
  char *root = package_lock_root(arena, lock);
  return package_toml(runtime, arena, package_path(arena, root, PACKAGE_MANIFEST),
                      "entries.android", 0);
}

static ZxValue project_entries(ZxRuntime *runtime, Arena *arena, const char *manifest) {
  ZxValue entries = package_toml(runtime, arena, manifest, "entries", 0);
  for (size_t i = 0; i < entries.heap->length; i++) {
    const char *name =
        package_string(runtime, arena, entries.heap->keys[i], "entry name");
    const char *source =
        package_string(runtime, arena, entries.heap->items[i], "entry source");
    if (!package_subpath(name) || strchr(name, '/') || !package_subpath(source)) {
      zx_error("invalid build entry %s = %s in %s", name, source, manifest);
    }
  }
  return entries;
}

ZxValue package_build_entries(ZxRuntime *runtime, Arena *arena, const char *root) {
  const char *manifest = package_path(arena, root, PACKAGE_MANIFEST);
  if (!package_exists(manifest)) {
    zx_error("%s has no %s to list its build entries", root, PACKAGE_MANIFEST);
  }
  ZxValue entries = project_entries(runtime, arena, manifest);
  if (!entries.heap->length) {
    zx_error("%s lists no [entries] to build", manifest);
  }
  return entries;
}

static const char *configured_entry(ZxRuntime *r, Arena *arena, const char *manifest,
                                    const char *name) {
  ZxValue package = read_table(r, arena, manifest, "package", 0, "entry");
  ZxValue entry = package_field(r, package, "entry");
  if (entry.type == ZX_VOID) {
    ZxValue app = read_table(r, arena, manifest, "app", 0, "source");
    entry = package_field(r, app, "source");
  }
  if (entry.type == ZX_VOID) {
    ZxValue entries = project_entries(r, arena, manifest);
    if (!entries.heap->length) {
      return NULL;
    }
    entry = package_field(r, entries, name);
    if (entry.type == ZX_VOID) {
      entry = package_field(r, entries, "main");
    }
    if (entry.type == ZX_VOID && entries.heap->length == 1) {
      entry = entries.heap->items[0];
    }
    if (entry.type == ZX_VOID) {
      zx_error("multiple entries in %s; set [package] entry or run a source file",
               manifest);
    }
  }
  const char *source = package_string(r, arena, entry, "entry");
  if (!package_subpath(source)) {
    zx_error("invalid entry path %s in %s", source, manifest);
  }
  return source;
}

static const char *discover_entry(Arena *arena, const char *root) {
  static const char *stems[] = {"main",    "src/main", "app",
                                "src/app", "index",    "src/index"};
  static const char *extensions[] = {"lua", "c",    "ts",  "tsx",  "js",
                                     "mjs", "html", "htm", "java", "py"};
  for (size_t i = 0; i < sizeof stems / sizeof *stems; i++) {
    const char *match = NULL;
    for (size_t j = 0; j < sizeof extensions / sizeof *extensions; j++) {
      char candidate[32];
      snprintf(candidate, sizeof candidate, "%s.%s", stems[i], extensions[j]);
      HostFileInfo status;
      if (host_stat(package_path(arena, root, candidate), 1, &status) ||
          status.kind != HOST_FILE) {
        continue;
      }
      if (match) {
        zx_error("both %s and %s found in %s; run a source file or set [package] entry "
                 "in %s",
                 match, candidate, root, PACKAGE_MANIFEST);
      }
      match = source_text(arena, candidate, strlen(candidate));
    }
    if (match) {
      return match;
    }
  }
  zx_error("no entry in %s; add main.lua, main.c, main.java, main.py, main.ts, "
           "main.tsx or set "
           "[package] "
           "entry in %s",
           root, PACKAGE_MANIFEST);
}

const char *package_run_entry(ZxRuntime *r, Arena *arena, const char *folder) {
  char *root = host_realpath(folder);
  if (!root) {
    zx_error("cannot resolve project directory %s", folder);
  }
  const char *name = strrchr(root, '/') + 1;
  const char *manifest = package_path(arena, root, PACKAGE_MANIFEST);
  int exists = package_exists(manifest);
  const char *entry = exists ? configured_entry(r, arena, manifest, name) : NULL;
  if (!entry) {
    entry = discover_entry(arena, root);
  }
  const char *source = package_path(arena, root, entry);
  HostFileInfo status;
  if (host_stat(source, 1, &status) || status.kind != HOST_FILE) {
    zx_error("cannot find entry %s declared in %s", entry, manifest);
  }
  if (!exists) {
    FILE *file = host_fopen(manifest, "wx");
    if (!file) {
      zx_error("cannot create %s: %s", manifest, strerror(errno));
    }
    const char *key = package_component(name, strlen(name)) ? name : "main";
    int written = fprintf(file, "[entries]\n%s = \"%s\"\n", key, entry);
    if (fclose(file) || written < 0) {
      host_unlink(manifest);
      zx_error("cannot write %s", manifest);
    }
    fprintf(stderr, "Created %s for %s\n", manifest, entry);
  }
  free(root);
  return source;
}

static ZxValue read_lock(ZxRuntime *runtime, Arena *arena, const char *path) {
  if (!package_exists(path)) {
    zx_error("package lock missing: %s; run ziran update to create it", path);
  }
  ZxValue lock = package_json(runtime, arena, path);
  ZxValue format = package_field(runtime, lock, "format");
  ZxValue records = package_field(runtime, lock, "packages");
  if (format.type != ZX_NUMBER || format.number != PACKAGE_FORMAT ||
      records.type != ZX_OBJECT) {
    zx_error("unsupported package lock: %s; run ziran update to write format %d", path,
             PACKAGE_FORMAT);
  }
  return lock;
}

ZxValue package_lock(ZxRuntime *runtime, Arena *arena, const char *path) {
  return package_field(runtime, read_lock(runtime, arena, path), "packages");
}

ZxValue package_locked(ZxRuntime *r, Arena *arena, const char *path, ZxValue requests) {
  ZxValue lock = read_lock(r, arena, path);
  const char *tables[] = {"imports", "sources", "globals"};
  for (size_t i = 0; i < sizeof tables / sizeof *tables; i++) {
    const char *table = tables[i];
    ZxValue current = package_map(r, arena, package_lock_root(arena, path), table);
    ZxValue prior = package_field(r, lock, table);
    if (!current.heap->length && prior.type == ZX_VOID) {
      continue;
    }
    if (prior.type != ZX_OBJECT || prior.heap->length != current.heap->length) {
      zx_error("[%s] changed; run ziran update", table);
    }
    for (size_t j = 0; j < current.heap->length; j++) {
      ZxValue old = zx_get(r, prior, current.heap->keys[j]),
              value = current.heap->items[j];
      if (old.type != ZX_STRING || old.heap->length != value.heap->length ||
          memcmp(old.heap->text, value.heap->text,
                 value.heap->length * sizeof(uint16_t))) {
        zx_error("[%s] changed for %s; run ziran update", table,
                 package_string(r, arena, current.heap->keys[j], "key"));
      }
    }
  }
  ZxValue recorded = package_field(r, lock, "dependencies");
  ZxValue packages = package_field(r, lock, "packages");
  if (recorded.type != ZX_OBJECT || recorded.heap->length != requests.heap->length) {
    zx_error("package manifest changed; run ziran update");
  }
  for (size_t i = 0; i < requests.heap->length; i++) {
    ZxValue key = requests.heap->keys[i];
    ZxValue prior = zx_get(r, recorded, key), value = requests.heap->items[i];
    if (prior.type != ZX_STRING || prior.heap->length != value.heap->length ||
        memcmp(prior.heap->text, value.heap->text,
               value.heap->length * sizeof(uint16_t)) ||
        zx_get(r, packages, key).type != ZX_OBJECT) {
      zx_error("package manifest changed; run ziran update");
    }
    ZxValue record = zx_get(r, packages, key);
    if (package_local_record(r, record)) {
      continue;
    }
    const char *pin = package_string(r, arena, value, "pinned version");
    const char *locked = package_string(r, arena, package_field(r, record, "commit"),
                                        "locked commit");
    ZxValue build = package_field(r, record, "build");
    const char *locked_build = build.type == ZX_STRING
                                   ? package_string(r, arena, build, "locked build")
                                   : NULL;
    int differs = value.heap->length == 40
                      ? strcmp(pin, locked)
                      : value.heap->length == 81 &&
                            (memcmp(pin, locked, 40) || !locked_build ||
                             strcmp(pin + 41, locked_build));
    if (differs) {
      zx_error("locked package version differs from its pin; run ziran update");
    }
  }
  return packages;
}

char *package_lock_root(Arena *arena, const char *lock) {
  char *root = source_text(arena, lock, strlen(lock));
  if (!host_parent(root)) {
    zx_error("invalid package lock path: %s", lock);
  }
  return root;
}

const char *package_provider_name(Arena *arena, const char *name,
                                  const char *descriptor) {
  const char *slash = strrchr(descriptor, '/');
  const char *provider = package_slug(name);
  if (slash) {
    const char *start = slash;
    while (start > descriptor && start[-1] != '/') {
      start--;
    }
    provider = source_text(arena, start, (size_t)(slash - start));
  } else {
    size_t length = strlen(provider);
    if (length > 7 && !strcmp(provider + length - 7, "-module")) {
      provider = source_text(arena, provider, length - 7);
    }
  }
  if (!package_component(provider, strlen(provider))) {
    zx_error("invalid provider name: %s", provider);
  }
  return provider;
}

/* The public filename comes from the package, even for a lone index.zx.
   Keep multiple images together, including any published ZX resources. */
static const char *single_image(ZxRuntime *r, Arena *arena, ZxValue record) {
  ZxValue files = package_field(r, record, "files");
  if (files.type != ZX_OBJECT) {
    return NULL;
  }
  const char *image = NULL;
  for (size_t i = 0; i < files.heap->length; i++) {
    const char *file = package_string(r, arena, files.heap->keys[i], "filename");
    const char *extension = strrchr(file, '.');
    if (extension && !strcmp(extension, ".zx")) {
      if (image) {
        return NULL;
      }
      image = file;
    }
  }
  return image;
}

char *package_image_path(ZxRuntime *r, Arena *arena, const char *directory,
                         ZxValue record, const char *file) {
  const char *image = single_image(r, arena, record);
  if (!image || strcmp(image, file)) {
    return package_path(arena, directory, file);
  }
  size_t length = strlen(directory) + sizeof(".zx");
  char *path = source_alloc(arena, length);
  snprintf(path, length, "%s.zx", directory);
  return path;
}

static char *image_directory(Arena *arena, const char *lock, const char *name) {
  package_slug(name);
  return package_path(
      arena, package_path(arena, package_lock_root(arena, lock), "modules"), name);
}

char *package_snapshot_directory(Arena *arena, const char *root, const char *stamp) {
  return package_path(
      arena, package_path(arena, package_project_cache(arena, root), "packages"),
      stamp);
}

char *package_snapshot_root(Arena *arena, const char *lock) {
  size_t length;
  const char *bytes = package_read(arena, lock, &length);
  char stamp[65];
  package_install_stamp(arena, bytes, length, stamp);
  return package_snapshot_directory(arena, package_lock_root(arena, lock), stamp);
}

char *package_directory(Arena *arena, const char *lock, const char *name) {
  package_slug(name);
  return package_path(arena, package_snapshot_root(arena, lock), name);
}

/* The installed-tree stamp: the lock digest under the current modules/ layout,
   so a tree installed with another layout reads as out of date. */
void package_install_stamp(Arena *arena, const char *lock, size_t length,
                           char digest[65]) {
  static const char layout[] = "modules/OWNER/NAME.zx-or-directory;cached-hosts-v2\n";
  size_t prefix = sizeof layout - 1;
  char *bytes = source_alloc(arena, prefix + length);
  memcpy(bytes, layout, prefix);
  memcpy(bytes + prefix, lock, length);
  zx_sha256_hex(bytes, prefix + length, digest);
}

/* The [services] table: host services the project provides itself, each
   from a provider folder inside the project. */
static ZxValue project_services(ZxRuntime *r, Arena *arena, const char *root) {
  return package_toml(r, arena, package_path(arena, root, PACKAGE_MANIFEST), "services",
                      0);
}

static char *declared_service(Arena *arena, const char *root, const char *name,
                              const char *relative) {
  if (!package_subpath(relative) || !package_component(name, strlen(name)) ||
      !strcmp(name, "apps")) {
    zx_error("invalid project service declaration for %s: %s", name, relative);
  }
  char *path = package_path(arena, root, relative);
  char *directory = host_realpath(path);
  size_t prefix = strlen(root);
  if (!directory || strncmp(directory, root, prefix) || directory[prefix] != '/') {
    free(directory);
    zx_error("declared service %s needs its provider folder inside the project: %s",
             name, path);
  }
  char *manifest = package_path(arena, directory, "service.json");
  HostFileInfo status;
  if (host_stat(manifest, 1, &status) || status.kind != HOST_FILE ||
      !host_readable(manifest)) {
    free(directory);
    zx_error("declared service %s is missing its service.json: %s", name, manifest);
  }
  char *result = source_text(arena, directory, strlen(directory));
  free(directory);
  return result;
}

char *package_service_directory(ZxRuntime *r, Arena *arena, const char *root,
                                const char *name) {
  ZxValue value = package_field(r, project_services(r, arena, root), name);
  if (value.type == ZX_VOID) {
    return NULL;
  }
  return declared_service(arena, root, name,
                          package_string(r, arena, value, "service folder"));
}

ZxValue package_links(ZxRuntime *r, Arena *arena, const char *root) {
  const char *path = package_path(arena, root, PACKAGE_LINKS);
  if (!package_exists(path)) {
    return zx_object(r, NULL, NULL, 0);
  }
  return package_toml(r, arena, path, "links", 0);
}

int package_local_record(ZxRuntime *r, ZxValue record) {
  ZxValue local = package_field(r, record, "local");
  return local.type == ZX_BOOLEAN && local.number;
}

ZxValue package_link_manifest(ZxRuntime *r, Arena *arena, const char *name,
                              const char *path) {
  ZxValue manifest =
      package_json(r, arena, package_path(arena, path, PACKAGE_ROOT_MANIFEST));
  if (strcmp(name, package_string(r, arena, package_field(r, manifest, "name"),
                                  "link name"))) {
    zx_error("local link %s points to another package: %s", name, path);
  }
  package_check_format(r, arena, manifest, name);
  return manifest;
}

char *package_link_path(ZxRuntime *r, Arena *arena, const char *root,
                         ZxValue links, const char *name) {
  ZxValue value = package_field(r, links, name);
  if (value.type == ZX_VOID) {
    return NULL;
  }
  char *stored = package_string(r, arena, value, "link path");
  if (strpbrk(stored, "\r\n")) {
    zx_error("invalid local link for %s: %s", name, stored);
  }
  if (host_absolute(stored)) {
    return stored;
  }
  /* Relative entries may climb out of the project with ".." to reach
     sibling folders of the same workspace, so a relocated tree stays
     self-contained instead of reaching into the machine's other checkouts. */
  if (!link_subpath(stored)) {
    zx_error("invalid relative local link for %s: %s", name, stored);
  }
  return package_path(arena, root, stored);
}

static void verify_files(ZxRuntime *r, Arena *arena, ZxValue record,
                         const char *directory, const char *images) {
  ZxValue files = package_field(r, record, "files");
  if (files.type != ZX_OBJECT) {
    zx_error("invalid package file list: %s", directory);
  }
  for (size_t i = 0; i < files.heap->length; i++) {
    const char *name = package_string(r, arena, files.heap->keys[i], "filename");
    if (!package_subpath(name)) {
      zx_error("invalid package path: %s", name);
    }
    const char *extension = strrchr(name, '.');
    const char *path = extension && !strcmp(extension, ".zx")
                           ? package_image_path(r, arena, images, record, name)
                           : package_path(arena, directory, name);
    char *resolved = host_realpath(path);
    if (!resolved || strcmp(resolved, path)) {
      zx_error("missing or invalid package file: %s; run ziran install", path);
    }
    free(resolved);
    package_verify(path, package_string(r, arena, files.heap->items[i], "sha256"));
  }
}

static void check_local_dependencies(ZxRuntime *r, Arena *arena, const char *name,
                                     ZxValue current, ZxValue recorded) {
  validate_requests(r, arena, current);
  if (recorded.type != ZX_OBJECT || recorded.heap->length != current.heap->length) {
    zx_error("dependencies of local link %s changed; run ziran update", name);
  }
  for (size_t i = 0; i < current.heap->length; i++) {
    ZxValue value = current.heap->items[i];
    ZxValue old = zx_get(r, recorded, current.heap->keys[i]);
    if (old.type != ZX_STRING || old.heap->length != value.heap->length ||
        memcmp(old.heap->text, value.heap->text,
               value.heap->length * sizeof(uint16_t))) {
      zx_error("dependencies of local link %s changed; run ziran update", name);
    }
  }
}

void package_check(ZxRuntime *r, Arena *arena, const char *root, int announce) {
  const char *lock = package_path(arena, root, PACKAGE_LOCK);
  package_lock(r, arena, lock);
  ZxValue requests = package_requests(r, arena, root);
  ZxValue records = package_locked(r, arena, lock, requests);
  const char *stamp =
      package_path(arena, package_path(arena, root, "modules"), PACKAGE_STAMP);
  size_t length, stamp_length;
  const char *bytes = package_read(arena, lock, &length);
  const char *installed = package_read(arena, stamp, &stamp_length);
  char digest[65];
  package_install_stamp(arena, bytes, length, digest);
  if (stamp_length != 64 || memcmp(digest, installed, 64)) {
    zx_error("project modules do not match %s; run ziran install", PACKAGE_LOCK);
  }
  ZxValue services = project_services(r, arena, root);
  for (size_t i = 0; i < services.heap->length; i++) {
    declared_service(
        arena, root, package_string(r, arena, services.heap->keys[i], "service name"),
        package_string(r, arena, services.heap->items[i], "service folder"));
  }
  ZxValue links = package_links(r, arena, root);
  package_validate_imports(r, arena, root, package_map(r, arena, root, "imports"),
                           records, links);
  package_validate_globals(r, arena, root, package_map(r, arena, root, "globals"),
                           records, links);
  for (size_t i = 0; i < links.heap->length; i++) {
    const char *name = package_string(r, arena, links.heap->keys[i], "linked package");
    if (package_field(r, records, name).type != ZX_OBJECT) {
      zx_error("local link for unlocked package %s; run ziran unlink %s", name, name);
    }
    const char *path = package_link_path(r, arena, root, links, name);
    ZxValue linked = package_link_manifest(r, arena, name, path);
    ZxValue record = package_field(r, records, name);
    if (package_local_record(r, record)) {
      check_local_dependencies(r, arena, name,
                               package_manifest_dependencies(r, linked, name),
                               package_field(r, record, "dependencies"));
    }
    if (announce) {
      fprintf(stderr, "ziran: local package link %s -> %s\n", name, path);
    }
  }
  for (size_t i = 0; i < records.heap->length; i++) {
    const char *name = package_string(r, arena, records.heap->keys[i], "package name");
    ZxValue record = records.heap->items[i];
    /* Linked source was validated above and replaces the installed image.
       An unused published image may belong to an older wire revision. */
    if (package_link_path(r, arena, root, links, name)) {
      continue;
    }
    if (package_local_record(r, record)) {
      if (!package_link_path(r, arena, root, links, name)) {
        zx_error(
            "%s is linked locally and not published; run ziran link or ziran update",
            name);
      }
      continue;
    }
    const char *directory = package_directory(arena, lock, name);
    const char *manifest_digest = package_string(
        r, arena, package_field(r, record, "manifest_sha256"), "manifest_sha256");
    const char *manifest = package_field(r, record, "source").type == ZX_STRING
                               ? PACKAGE_ROOT_MANIFEST
                               : "manifest.json";
    package_verify(package_path(arena, directory, manifest), manifest_digest);
    verify_files(r, arena, record, directory, image_directory(arena, lock, name));
  }
}

static const char *default_entry(ZxRuntime *r, ZxValue entries, const char *name) {
  if (package_field(r, entries, "index").type == ZX_OBJECT) {
    return "index";
  }
  const char *slug = package_slug(name);
  if (package_field(r, entries, slug).type == ZX_OBJECT) {
    return slug;
  }
  if (entries.type == ZX_OBJECT && entries.heap->length == 1) {
    return NULL;
  }
  zx_error("%s has no default entry; use %s/<entry>", name, name);
}

/* Only exact project specifiers are aliases. A locked SDK name is always
   canonical, including when a library externalizes an imported entry. */
static const char *package_name(Arena *arena, const char *specifier,
                                const char **entry) {
  const char *owner = strchr(specifier, '/');
  const char *slash = owner ? strchr(owner + 1, '/') : NULL;
  *entry = slash ? slash + 1 : NULL;
  return slash ? source_text(arena, specifier, (size_t)(slash - specifier)) : specifier;
}

/* An [imports] or [globals] target names an entry of a locked package. */
static void validate_target(ZxRuntime *r, Arena *arena, const char *root,
                            const char *table, const char *alias, const char *target,
                            ZxValue records, ZxValue links) {
  const char *entry;
  const char *name = package_name(arena, target, &entry);
  ZxValue record = package_field(r, records, name);
  if (record.type != ZX_OBJECT) {
    zx_error("[%s] %s maps to an unlocked package: %s", table, alias, target);
  }
  const char *link = package_link_path(r, arena, root, links, name);
  if (link) {
    record = package_link_manifest(r, arena, name, link);
  }
  ZxValue entries = package_field(r, record, "entries");
  if (!entry) {
    default_entry(r, entries, name);
  } else if (!package_component(entry, strlen(entry)) ||
             package_field(r, entries, entry).type != ZX_OBJECT) {
    zx_error("[%s] %s maps to a missing package entry: %s", table, alias, target);
  }
}

void package_validate_imports(ZxRuntime *r, Arena *arena, const char *root,
                              ZxValue imports, ZxValue records, ZxValue links) {
  for (size_t i = 0; i < imports.heap->length; i++) {
    const char *alias = package_string(r, arena, imports.heap->keys[i], "import name");
    const char *target =
        package_string(r, arena, imports.heap->items[i], "import target");
    const char *entry;
    /* A node: name is a literal import key only. Keep package names, files
       and lock targets subject to their ordinary path validation. */
    const char *key = !strncmp(alias, "node:", 5) ? alias + 5 : alias;
    if (!package_subpath(key) || key[0] == '.' || !strcmp(alias, "ziran") ||
        package_field(r, records, package_name(arena, alias, &entry)).type != ZX_VOID) {
      zx_error("invalid or conflicting [imports] name: %s", alias);
    }
    validate_target(r, arena, root, "imports", alias, target, records, links);
  }
}

/* A global is a plain identifier. Sources use it without importing it and
   receive the export of that name from the mapped entry. */
void package_validate_globals(ZxRuntime *r, Arena *arena, const char *root,
                              ZxValue globals, ZxValue records, ZxValue links) {
  for (size_t i = 0; i < globals.heap->length; i++) {
    const char *name = package_string(r, arena, globals.heap->keys[i], "global name");
    const char *target =
        package_string(r, arena, globals.heap->items[i], "global target");
    int valid = name[0] && !(name[0] >= '0' && name[0] <= '9');
    for (const char *c = name; *c && valid; c++) {
      valid = (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') ||
              (*c >= '0' && *c <= '9') || *c == '_' || *c == '$';
    }
    if (!valid) {
      zx_error("invalid [globals] name: %s", name);
    }
    validate_target(r, arena, root, "globals", name, target, records, links);
  }
}

char *package_type_interface(Frontend *f, const char *image,
                             const char **image_origin) {
  *image_origin = image;
  Arena *arena = &f->arena;
  size_t size = strlen(image) + sizeof(".d.ts");
  char *path = source_alloc(arena, size);
  snprintf(path, size, "%s.d.ts", image);
  const char *root = package_find_root(arena, f->entry_dir);
  if (!root) {
    return package_exists(path) ? path : NULL;
  }
  const char *modules = package_path(arena, root, "modules");
  size_t prefix = strlen(modules);
  if (strncmp(image, modules, prefix) || image[prefix] != '/') {
    return package_exists(path) ? path : NULL;
  }
  /* Flat images use the package slug. The cached declaration still uses
     the original published entry name, which can be different. */
  const char *name = image + prefix + 1;
  const char *owner_end = strchr(name, '/');
  if (!owner_end) {
    return NULL;
  }
  const char *file = strchr(owner_end + 1, '/');
  const char *extension = strrchr(owner_end + 1, '.');
  if (!file && (!extension || strcmp(extension, ".zx"))) {
    return NULL;
  }
  ZxRuntime *r = f->runtime;
  const char *lock = package_path(arena, root, PACKAGE_LOCK);
  const char *package =
      source_text(arena, name, (size_t)((file ? file : extension) - name));
  ZxValue record = package_field(r, package_lock(r, arena, lock), package);
  if (record.type != ZX_OBJECT || package_local_record(r, record)) {
    return NULL;
  }
  const char *relative = file ? file + 1 : single_image(r, arena, record);
  if (!relative || !package_subpath(relative)) {
    return NULL;
  }
  /* Module IDs inside a flat image are still relative to the published entry,
     even when that entry has no declaration file. */
  if (!file) {
    *image_origin =
        package_path(arena, image_directory(arena, lock, package), relative);
  }
  size = strlen(relative) + sizeof(".d.ts");
  path = source_alloc(arena, size);
  snprintf(path, size, "%s.d.ts", relative);
  relative = path;
  ZxValue expected = package_field(r, package_field(r, record, "files"), relative);
  if (expected.type == ZX_VOID) {
    return NULL;
  }
  path = package_path(arena, package_directory(arena, lock, package), relative);
  package_verify(path, package_string(r, arena, expected, "interface SHA-256"));
  return path;
}

int package_has_mapping(Frontend *f, const char *import) {
  if (f->package_snapshot.type != ZX_OBJECT) {
    const char *root = package_find_root(&f->arena, f->entry_dir);
    if (!root) {
      return 0;
    }
    const char *lock = package_path(&f->arena, root, PACKAGE_LOCK);
    if (!package_exists(lock)) {
      return 0;
    }
    f->package_snapshot = read_lock(f->runtime, &f->arena, lock);
  }
  ZxValue imports = package_field(f->runtime, f->package_snapshot, "imports");
  return package_field(f->runtime, imports, import).type == ZX_STRING;
}

ZxValue package_globals(Frontend *f) {
  if (f->package_snapshot.type != ZX_OBJECT) {
    const char *root = package_find_root(&f->arena, f->entry_dir);
    const char *lock = root ? package_path(&f->arena, root, PACKAGE_LOCK) : NULL;
    if (!lock || !package_exists(lock)) {
      return zx_void();
    }
    f->package_snapshot = read_lock(f->runtime, &f->arena, lock);
  }
  return package_field(f->runtime, f->package_snapshot, "globals");
}

/* Installed and linked packages lie outside the project folder and name
   their own imports. */
int package_project_source(Frontend *f, const char *path) {
  const char *root = package_find_root(&f->arena, f->entry_dir);
  size_t length = root ? strlen(root) : 0;
  return root && !strncmp(path, root, length) && path[length] == '/';
}

/* A relative import can reach a sibling package before its first named
   import. Index all source roots before loading the entry, using the same
   canonical paths as relative import resolution. */
void package_source_roots(Frontend *f) {
  Arena *arena = &f->arena;
  ZxRuntime *r = f->runtime;
  const char *root = package_find_root(arena, f->entry_dir);
  const char *lock = root ? package_path(arena, root, PACKAGE_LOCK) : NULL;
  if (lock && package_exists(lock)) {
    f->package_snapshot = read_lock(r, arena, lock);
    ZxValue records = package_field(r, f->package_snapshot, "packages");
    ZxValue links = package_links(r, arena, root);
    for (size_t i = 0; i < records.heap->length; i++) {
      const char *name = package_string(r, arena, records.heap->keys[i], "package name");
      const char *link = package_link_path(r, arena, root, links, name);
      if (!link && package_field(r, records.heap->items[i], "source").type != ZX_STRING) {
        continue;
      }
      package_slug(name);
      const char *directory = link ? link : package_directory(arena, lock, name);
      char *resolved = host_realpath(directory);
      if (!resolved) {
        zx_error("cannot resolve source package %s at %s", name, directory);
      }
      PackageSource *s = source_alloc(arena, sizeof *s);
      s->name = name;
      s->directory = source_text(arena, resolved, strlen(resolved));
      free(resolved);
      s->linked = link != NULL;
      s->next = f->package_sources;
      f->package_sources = s;
    }
    return;
  }
  /* A package checkout locks nothing: the manifest names its dependencies
     and an entry build resolves them against the sibling checkouts that
     carry them in the same repository. */
  const char *own = root ? package_path(arena, root, PACKAGE_ROOT_MANIFEST) : NULL;
  if (!own || !package_exists(own)) {
    return;
  }
  ZxValue dependencies =
      package_field(r, package_json(r, arena, own), "dependencies");
  if (dependencies.type != ZX_OBJECT) {
    return;
  }
  for (size_t i = 0; i < dependencies.heap->length; i++) {
    const char *name =
        package_string(r, arena, dependencies.heap->keys[i], "package name");
    const char *slug = package_slug(name);
    char *sibling = source_alloc(arena, strlen(root) + strlen(slug) + 4);
    sprintf(sibling, "%s/../%s", root, slug);
    char *resolved = host_realpath(sibling);
    if (!resolved) {
      continue;
    }
    PackageSource *s = source_alloc(arena, sizeof *s);
    s->name = name;
    s->directory = source_text(arena, resolved, strlen(resolved));
    free(resolved);
    s->linked = 1;
    s->next = f->package_sources;
    f->package_sources = s;
  }
}

char *package_resolve(Frontend *f, const char *import, PackageImport kind) {
  Arena *arena = &f->arena;
  ZxRuntime *r = f->runtime;
  const char *root = package_find_root(arena, f->entry_dir);
  /* Rule for builds outside any project: packages are SDK packages, taken
     from the SDK tree the running compiler belongs to, which the launcher
     exports as ZIRAN_ROOT. A rootless build has no manifest to ground
     imports and no lock to consult, so every package import resolves
     against the SDK's module tree or fails by name. */
  const char *sdk = NULL;
  if (!root) {
    sdk = getenv("ZIRAN_ROOT");
    if (!sdk || !*sdk) {
      zx_error("import %s requires a project %s with [imports] or [dependencies], "
               "or an SDK build with ZIRAN_ROOT set",
               import, PACKAGE_MANIFEST);
    }
  }
  const char *lock = root ? package_path(arena, root, PACKAGE_LOCK) : NULL;
  /* A package checkout locks nothing; name imports resolve through the
     linked sibling sources indexed before the entry loaded. */
  if (f->package_snapshot.type != ZX_OBJECT && package_exists(lock)) {
    f->package_snapshot = read_lock(r, arena, lock);
  }
  ZxValue snapshot = f->package_snapshot;
  ZxValue mapped = package_field(r, package_field(r, snapshot, "imports"), import);
  if (mapped.type == ZX_STRING) {
    import = package_string(r, arena, mapped, "import target");
  }
  const char *entry;
  const char *name = package_name(arena, import, &entry);
  if (sdk) {
    const char *slug = package_slug(name);
    char *candidate = source_alloc(arena, strlen(sdk) + strlen(slug) + 10);
    sprintf(candidate, "%s/modules/%s", sdk, slug);
    char *found = host_realpath(candidate);
    if (!found) {
      zx_error("SDK build has no package %s under %s/modules", name, sdk);
    }
    PackageSource *s = source_alloc(arena, sizeof *s);
    s->name = name;
    s->directory = source_text(arena, found, strlen(found));
    free(found);
    s->linked = 1;
    s->next = f->package_sources;
    f->package_sources = s;
  }
  PackageSource *source = f->package_sources;
  while (source && strcmp(source->name, name)) {
    source = source->next;
  }
  ZxValue record = package_field(r, package_field(r, snapshot, "packages"), name);
  int self = 0;
  if (record.type != ZX_OBJECT && root) {
    const char *own = package_path(arena, root, PACKAGE_ROOT_MANIFEST);
    if (package_exists(own)) {
      ZxValue manifest = package_json(r, arena, own);
      ZxValue own_name = package_field(r, manifest, "name");
      if (own_name.type == ZX_STRING &&
          !strcmp(package_string(r, arena, own_name, "name"), name)) {
        record = manifest;
        self = 1;
      }
    }
  }
  if (record.type != ZX_OBJECT) {
    /* A package checkout locks nothing: a linked sibling checkout's own
       manifest stands in for the published record. */
    if (source && source->linked) {
      record = package_link_manifest(r, arena, name, source->directory);
    } else {
      zx_error("unmapped import %s: add an exact [imports] mapping or lock %s in %s",
               import, name, PACKAGE_LOCK);
    }
  }
  package_slug(name);
  PackageSource own_source = {.name = name, .directory = root, .linked = 1};
  if (self) {
    source = &own_source;
  }
  const char *link = self ? root : source && source->linked ? source->directory : NULL;
  const char *directory = self     ? root
                          : source ? source->directory
                                   : package_directory(arena, lock, name);
  const char *suffix = entry ? strrchr(entry, '.') : NULL;
  int type_asset = kind == PACKAGE_TYPES && suffix && !strcmp(suffix, ".ts");
  if (kind == PACKAGE_RESOURCE || type_asset) {
    if (!entry || !package_subpath(entry) ||
        (!link &&
         package_field(r, package_field(r, record, "assets_files"), entry).type !=
             ZX_STRING)) {
      zx_error("package resource is not published: %s", import);
    }
    char *path = !link && suffix && !strcmp(suffix, ".zx")
                     ? package_image_path(r, arena, image_directory(arena, lock, name),
                                          record, entry)
                     : package_path(arena, directory, entry);
    if (!link) {
      package_verify(
          path, package_string(
                    r, arena,
                    package_field(r, package_field(r, record, "assets_files"), entry),
                    "asset SHA-256"));
    }
    return path;
  }
  ZxValue manifest = link ? package_link_manifest(r, arena, name, link) : record;
  ZxValue entries = package_field(r, manifest, "entries");
  if (!entry) {
    entry = default_entry(r, entries, name);
  }
  /* An entry with a dot or a slash names a file inside the package rather
     than a manifest entry: language importers reach a dependency's other
     sources by package name plus path, which stays inside that one package
     and uses the checkout the lock and its links already declare. */
  if (entry && !package_component(entry, strlen(entry))) {
    if (kind != PACKAGE_SOURCE) {
      zx_error("package entry is not published: %s", import);
    }
    if (!link) {
      zx_error("package file %s resolves only against a linked checkout of %s",
               entry, name);
    }
    if (!package_subpath(entry)) {
      zx_error("invalid package file path: %s", import);
    }
    char *found = host_realpath(package_path(arena, directory, entry));
    if (!found) {
      zx_error("module or resource does not exist: %s", import);
    }
    char *path = source_text(arena, found, strlen(found));
    free(found);
    return path;
  }
  ZxValue artifact = entry ? package_field(r, entries, entry) : entries.heap->items[0];
  if (artifact.type != ZX_OBJECT ||
      (entry && !package_component(entry, strlen(entry)))) {
    zx_error("package entry is not published: %s", import);
  }
  const char *field = source ? "source" : "file";
  ZxValue capability = package_field(r, artifact, "capability");
  if (capability.type != ZX_VOID &&
      !distribution_capability(package_string(r, arena, capability, "capability"))) {
    field = source ? "excludedSource" : "excludedFile";
  }
  const char *file = package_string(r, arena, package_field(r, artifact, field), field);
  if (!package_subpath(file)) {
    zx_error("invalid package entry path: %s", file);
  }
  char *path = source ? package_path(arena, directory, file)
                      : package_image_path(r, arena, image_directory(arena, lock, name),
                                           record, file);
  if (!link) {
    ZxValue files = package_field(r, record, "files");
    package_verify(
        path, package_string(r, arena, package_field(r, files, file), "entry SHA-256"));
    ZxValue interface = package_field(r, artifact, "interface");
    if (interface.type == ZX_STRING) {
      const char *declaration = package_string(r, arena, interface, "interface");
      if (!package_subpath(declaration)) {
        zx_error("invalid package interface: %s", declaration);
      }
      package_verify(package_path(arena, directory, declaration),
                     package_string(r, arena, package_field(r, files, declaration),
                                    "interface SHA-256"));
    }
  }
  return path;
}
