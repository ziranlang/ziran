#ifndef ZIRAN_PYTHON_SYNTAX_CACHE_H
#define ZIRAN_PYTHON_SYNTAX_CACHE_H
#include "../../platform/files.h"
#include "../../zx/sha256.h"
#include "../packages.h"

/* One atomic entry per source and cache kind bounds growth across edits. */
typedef struct {
  const char *directory, *path, *base;
  char key[65];
} PythonCacheEntry;

static char *python_cache_read(Arena *arena, const PythonCacheEntry *cache,
                               size_t *size) {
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
      *size = length - 128;
      result = source_text(arena, bytes + 128, *size);
    }
  }
  host_unmap(bytes, length);
  return result;
}

static void python_cache_identity(ZxSha256 *hash, const HostFileInfo *info) {
#ifndef _WIN32
  zx_sha256_update(hash, &info->device, sizeof info->device);
  zx_sha256_update(hash, &info->inode, sizeof info->inode);
#endif
  zx_sha256_update(hash, &info->changed_ns, sizeof info->changed_ns);
  zx_sha256_update(hash, &info->size, sizeof info->size);
}

static char *python_syntax_read(Source *source, PythonCacheEntry *cache) {
  char *python = host_find_program("python3");
  HostFileInfo info;
  if (!python || host_stat(python, 1, &info) || info.kind != HOST_FILE) {
    free(python);
    return NULL;
  }
  ZxSha256 hash = zx_sha256_begin();
  zx_sha256_update(&hash, python, strlen(python) + 1);
  free(python);
  python_cache_identity(&hash, &info);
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
  cache->base = base;
  cache->directory = package_path(arena, base, "compiler/python");
  char id[65];
  zx_sha256_hex(source->path, strlen(source->path), id);
  cache->path = package_path(arena, cache->directory, id);
  size_t size;
  return python_cache_read(arena, cache, &size);
}

static void python_cache_write(Arena *arena, const PythonCacheEntry *cache,
                               const void *bytes, size_t length) {
  if (!cache->path || host_mkdirs(cache->directory) ||
      !host_private_directory(cache->directory)) {
    return;
  }
  char *tmp = package_path(arena, cache->directory, ".entry-XXXXXX");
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

/* Only a validated, warning-free syntax entry is eligible. Every import node
   has its exact kind between spaces in the preorder protocol. A match inside
   a quoted literal is conservative and only prevents reuse. Never cache a
   dependency graph on the strength of the entry file alone. */
static int script_entry(Source *source, PythonCacheEntry *cache) {
  PythonCacheEntry syntax = {0};
  const char *records = python_syntax_read(source, &syntax);
  if (!records || strstr(records, " Import ") || strstr(records, " ImportFrom ")) {
    return 0;
  }
  HostFileInfo compiler;
  if (host_stat("/proc/self/exe", 1, &compiler) || compiler.kind != HOST_FILE) {
    return 0;
  }
  ZxSha256 hash = zx_sha256_begin();
  zx_sha256_update(&hash, syntax.key, 64);
  zx_sha256_update(&hash, source->path, strlen(source->path));
  python_cache_identity(&hash, &compiler);
  zx_sha256_finish(hash, cache->key);
  char id[65];
  zx_sha256_hex(source->path, strlen(source->path), id);
  cache->directory = package_path(source->arena, syntax.base, "compiler/zx03");
  cache->path = package_path(source->arena, cache->directory, id);
  return 1;
}

CompilerImage python_read_script(Source *source) {
  PythonCacheEntry cache = {0};
  CompilerImage image = {0};
  if (script_entry(source, &cache)) {
    image.data =
        (unsigned char *)python_cache_read(source->arena, &cache, &image.length);
    image.capacity = image.length;
  }
  return image;
}

void python_write_script(Source *source, CompilerImage image) {
  PythonCacheEntry cache = {0};
  if (script_entry(source, &cache)) {
    python_cache_write(source->arena, &cache, image.data, image.length);
  }
}
#endif
