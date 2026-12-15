#ifndef ZIRAN_PYTHON_SYNTAX_CACHE_H
#define ZIRAN_PYTHON_SYNTAX_CACHE_H
#include "../../platform/files.h"
#include "../../zx/sha256.h"
#include "../packages.h"

/* Cache only CPython's syntax records. Binding, imports and target-specific
   lowering always run with the current compiler and dependency graph. One
   atomically replaced file per source bounds growth across edits. */
typedef struct {
  const char *directory, *path;
  char key[65];
} PythonSyntaxCache;

static char *python_syntax_read(Source *source, PythonSyntaxCache *cache) {
  char *python = host_find_program("python3");
  HostFileInfo info;
  if (!python || host_stat(python, 1, &info) || info.kind != HOST_FILE) {
    free(python);
    return NULL;
  }
  ZxSha256 hash = zx_sha256_begin();
  zx_sha256_update(&hash, python, strlen(python) + 1);
  free(python);
  zx_sha256_update(&hash, &info.changed_ns, sizeof info.changed_ns);
  zx_sha256_update(&hash, &info.size, sizeof info.size);
  zx_sha256_update(&hash, grammar, sizeof grammar);
  zx_sha256_update(&hash, source->text, source->length);
  zx_sha256_finish(hash, cache->key);

  /* An editor overlay may differ from the file read by another build. */
  FILE *disk = host_fopen(source->path, "rb");
  if (!disk) {
    return NULL;
  }
  char chunk[4096];
  size_t at = 0;
  while (at < source->length) {
    size_t n = source->length - at;
    if (n > sizeof chunk) {
      n = sizeof chunk;
    }
    if (fread(chunk, 1, n, disk) != n || memcmp(source->text + at, chunk, n)) {
      break;
    }
    at += n;
  }
  int same = at == source->length && fgetc(disk) == EOF && !ferror(disk);
  fclose(disk);
  if (!same) {
    return NULL;
  }
  char *home = host_cache_home();
  if (!home) {
    return NULL;
  }
  free(home);
  Arena *arena = source->arena;
  char *dir = source_text(arena, source->path, strlen(source->path));
  if (!host_parent(dir)) {
    return NULL;
  }
  const char *root = package_find_root(arena, dir);
  char *base = package_project_cache(arena, root ? root : dir);
  cache->directory = package_path(arena, base, "compiler/python");
  char id[65];
  zx_sha256_hex(source->path, strlen(source->path), id);
  cache->path = package_path(arena, cache->directory, id);
  if (!host_private_directory(cache->directory)) {
    return NULL;
  }
  size_t length;
  const char *bytes = host_map_regular(cache->path, &length);
  if (!bytes) {
    return NULL;
  }
  char *result = NULL;
  if (length > 128 && !memcmp(bytes, cache->key, 64)) {
    char digest[65];
    zx_sha256_hex(bytes + 128, length - 128, digest);
    if (!memcmp(bytes + 64, digest, 64)) {
      result = source_text(arena, bytes + 128, length - 128);
    }
  }
  host_unmap(bytes, length);
  return result;
}

static void python_syntax_write(Arena *arena, const PythonSyntaxCache *cache,
                                const char *bytes, size_t length) {
  if (!cache->path || host_mkdirs(cache->directory) ||
      !host_private_directory(cache->directory)) {
    return;
  }
  char *tmp = package_path(arena, cache->directory, ".syntax-XXXXXX");
  FILE *file = host_temp_file(tmp);
  if (!file) {
    return;
  }
  char digest[65];
  zx_sha256_hex(bytes, length, digest);
  int complete = fwrite(cache->key, 1, 64, file) == 64 &&
                 fwrite(digest, 1, 64, file) == 64 &&
                 fwrite(bytes, 1, length, file) == length;
  if (fclose(file) || !complete || host_rename(tmp, cache->path)) {
    host_unlink(tmp);
  }
}
#endif
