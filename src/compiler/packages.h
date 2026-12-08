#ifndef ZIRAN_COMPILER_PACKAGES_H
#define ZIRAN_COMPILER_PACKAGES_H

#include "source.h"
#include "../zx/json.h"
#include "../zx/sha256.h"
#include <ctype.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Explicit package imports use only a committed lockfile and verified cache.
   Updating the registry is a separate operation: `ziran pkg update`. */
static inline ZxValue package_field(ZxRuntime *runtime, ZxValue object,
                                    const char *name) {
  return zx_get(runtime, object, zx_utf8(runtime, name));
}

static inline char *package_string(ZxRuntime *runtime, Arena *arena, ZxValue value,
                                   const char *field) {
  if (value.type != ZX_STRING) {
    zx_error("invalid package lock field: %s", field);
  }
  char *text = zx_to_utf8(runtime, value);
  size_t length = strlen(text);
  if (length != value.heap->length) {
    zx_error("package lock field must contain ASCII: %s", field);
  }
  char *result = source_text(arena, text, length);
  free(text);
  return result;
}

static inline int package_component(const char *text, size_t length) {
  if (!length || text[0] == '.' || text[0] == '-') {
    return 0;
  }
  for (size_t i = 0; i < length; i++) {
    unsigned char byte = text[i];
    if (!((byte >= 'a' && byte <= 'z') || (byte >= '0' && byte <= '9') || byte == '-' ||
          byte == '_')) {
      return 0;
    }
  }
  return 1;
}

static inline int package_hex(const char *text, size_t length) {
  if (strlen(text) != length) {
    return 0;
  }
  for (size_t i = 0; i < length; i++) {
    if (!((text[i] >= '0' && text[i] <= '9') || (text[i] >= 'a' && text[i] <= 'f'))) {
      return 0;
    }
  }
  return 1;
}

static inline char *package_read(Arena *arena, const char *path, size_t *length) {
  FILE *file = fopen(path, "rb");
  if (!file) {
    zx_error("package file missing: %s; run ziran pkg update", path);
  }
  struct stat status;
  if (fstat(fileno(file), &status) || !S_ISREG(status.st_mode) || status.st_size < 0 ||
      (uint64_t)status.st_size > SIZE_MAX - 1) {
    zx_error("invalid package file: %s", path);
  }
  *length = (size_t)status.st_size;
  char *bytes = source_alloc(arena, *length + 1);
  if (fread(bytes, 1, *length, file) != *length || ferror(file) || fclose(file)) {
    zx_error("cannot read package file: %s", path);
  }
  return bytes;
}

static inline char *package_verified(Arena *arena, const char *path,
                                     const char *expected, size_t *length) {
  if (!package_hex(expected, 64)) {
    zx_error("invalid package digest for %s", path);
  }
  char *bytes = package_read(arena, path, length);
  char actual[65];
  zx_sha256_hex(bytes, *length, actual);
  if (strcmp(expected, actual)) {
    zx_error("package digest mismatch: %s; run ziran pkg update", path);
  }
  return bytes;
}

static inline void package_verify(Arena *arena, const char *path,
                                  const char *expected) {
  size_t length;
  package_verified(arena, path, expected, &length);
}

static inline char *package_find_lock(Arena *arena, const char *source) {
  char *directory = source_text(arena, source, strlen(source));
  char *slash = strrchr(directory, '/');
  if (!slash) {
    return NULL;
  }
  *slash = 0;
  for (;;) {
    size_t size = strlen(directory) + sizeof("/ziran-packages.lock");
    char *path = source_alloc(arena, size);
    snprintf(path, size, "%s/ziran-packages.lock", directory);
    struct stat status;
    if (!stat(path, &status) && S_ISREG(status.st_mode)) {
      return path;
    }
    slash = strrchr(directory, '/');
    if (!slash || !directory[0]) {
      break;
    }
    *slash = 0;
  }
  return NULL;
}

static inline ZxValue package_lock(ZxRuntime *runtime, Arena *arena, const char *path) {
  size_t length;
  char *bytes = package_read(arena, path, &length);
  ZxValue lock = zx_json_parse(runtime, zx_utf8_bytes(runtime, bytes, length), 0);
  ZxValue format = package_field(runtime, lock, "format"),
          packages = package_field(runtime, lock, "packages");
  if (format.type != ZX_NUMBER || format.number != 1 || packages.type != ZX_OBJECT) {
    zx_error("unsupported package lock format: %s", path);
  }
  return packages;
}

static inline char *package_directory(Arena *arena, const char *name,
                                      const char *commit) {
  const char *slash = strchr(name, '/');
  if (!slash || !package_component(name, (size_t)(slash - name)) ||
      !package_component(slash + 1, strlen(slash + 1)) || !package_hex(commit, 40)) {
    zx_error("invalid locked package or commit: %s", name);
  }
  const char *cache = getenv("ZIRAN_SDK_HOME");
  if (!cache || !cache[0]) {
    const char *xdg = getenv("XDG_CACHE_HOME");
    const char *base = xdg && xdg[0] ? xdg : getenv("HOME");
    if (!base || !base[0]) {
      zx_error(
          "set ZIRAN_SDK_HOME, XDG_CACHE_HOME or HOME to locate the ZX package cache");
    }
    const char *suffix = xdg && xdg[0] ? "/ziran/sdk" : "/.cache/ziran/sdk";
    size_t size = strlen(base) + strlen(suffix) + 1;
    char *default_cache = source_alloc(arena, size);
    snprintf(default_cache, size, "%s%s", base, suffix);
    cache = default_cache;
  }
  size_t size = strlen(cache) + strlen(name) + strlen(commit) + 3;
  char *directory = source_alloc(arena, size);
  snprintf(directory, size, "%s/%s/%s", cache, name, commit);
  return directory;
}

static inline char *package_resolve(ZxRuntime *runtime, Arena *arena,
                                    const char *source, const char *import) {
  const char *owner = import + 1;
  const char *first = strchr(owner, '/');
  const char *second = first ? strchr(first + 1, '/') : NULL;
  if (import[0] != '@' || !first || !second || strchr(second + 1, '/') ||
      !package_component(owner, (size_t)(first - owner)) ||
      !package_component(first + 1, (size_t)(second - first - 1)) ||
      !package_component(second + 1, strlen(second + 1)) || strchr(second + 1, '.')) {
    zx_error("package imports require @owner/package/entry: %s", import);
  }
  char *name = source_text(arena, owner, (size_t)(second - owner));
  const char *entry = second + 1;
  char *lock_path = package_find_lock(arena, source);
  if (!lock_path) {
    zx_error("no ziran-packages.lock for %s; run ziran pkg update", source);
  }
  ZxValue packages = package_lock(runtime, arena, lock_path);
  ZxValue package = package_field(runtime, packages, name);
  if (package.type != ZX_OBJECT) {
    zx_error("package %s is not locked in %s; run ziran pkg update", name, lock_path);
  }
  char *commit = package_string(runtime, arena,
                                package_field(runtime, package, "commit"), "commit");
  char *directory = package_directory(arena, name, commit);
  size_t size = strlen(directory) + sizeof("/manifest.json");
  char *manifest_path = source_alloc(arena, size);
  snprintf(manifest_path, size, "%s/manifest.json", directory);
  char *manifest_hash =
      package_string(runtime, arena, package_field(runtime, package, "manifest_sha256"),
                     "manifest_sha256");
  package_verify(arena, manifest_path, manifest_hash);

  ZxValue entries = package_field(runtime, package, "entries");
  ZxValue artifact = package_field(runtime, entries, entry);
  if (artifact.type != ZX_OBJECT) {
    zx_error("package %s has no locked entry %s", name, entry);
  }
  char *file = package_string(runtime, arena, package_field(runtime, artifact, "file"),
                              "entries.file");
  size = strlen(entry) + sizeof(".zx");
  char *expected = source_alloc(arena, size);
  snprintf(expected, size, "%s.zx", entry);
  if (strcmp(file, expected)) {
    zx_error("package %s entry %s has an invalid image filename", name, entry);
  }
  size = strlen(directory) + strlen(file) + 2;
  char *path = source_alloc(arena, size);
  snprintf(path, size, "%s/%s", directory, file);
  package_verify(arena, path,
                 package_string(runtime, arena,
                                package_field(runtime, artifact, "sha256"),
                                "entries.sha256"));

  char *interface =
      package_string(runtime, arena, package_field(runtime, artifact, "interface"),
                     "entries.interface");
  size = strlen(entry) + sizeof(".zx.d.ts");
  expected = source_alloc(arena, size);
  snprintf(expected, size, "%s.zx.d.ts", entry);
  if (strcmp(interface, expected)) {
    zx_error("package %s entry %s has an invalid interface filename", name, entry);
  }
  size = strlen(directory) + strlen(interface) + 2;
  char *interface_path = source_alloc(arena, size);
  snprintf(interface_path, size, "%s/%s", directory, interface);
  package_verify(arena, interface_path,
                 package_string(runtime, arena,
                                package_field(runtime, artifact, "interface_sha256"),
                                "entries.interface_sha256"));
  return path;
}

#endif
