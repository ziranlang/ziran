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

/* Only explicit sibling Python files have a fixed resolution rule. Check
   every import edge, including aliases of an already visited module. A
   symlink, a package, or an extension search can change the target without
   changing the bytes at its previous canonical path. */
static int sibling(const char *dir, size_t length, const char *path) {
  if (strncmp(path, dir, length)) {
    return 0;
  }
  const char *name = path + length;
  size_t n = strlen(name);
  return n > 3 && !strchr(name, '/') && !strcmp(name + n - 3, ".py");
}

/* NUL-terminated basenames and fixed-width source hashes, then an empty
   name. Tie the entire list to the image in a single atomic cache write. */
int python_script_inputs(Frontend *f, PythonScript *script) {
  Source *source = &script->source;
  const char *dir = source->path;
  size_t prefix = (size_t)(strrchr(dir, '/') - dir) + 1;
  size_t size = 1;
  if (strcmp(f->entry->path, dir) || f->entry->source.length != source->length ||
      memcmp(f->entry->source.text, source->text, source->length)) {
    return 0;
  }
  for (SourceModule *m = f->modules; m; m = m->next) {
    if (!sibling(dir, prefix, m->path) || !m->tree || m->inline_script) {
      return 0;
    }
    for (Node *n = m->tree->items; n; n = n->next) {
      if (n->kind != N_IMPORT || !strcmp(n->text, "ziran")) {
        continue;
      }
      if (strncmp(n->text, "./", 2) || !n->a || !n->a->text ||
          !sibling(dir, prefix, n->a->text) ||
          strcmp(n->text + 2, n->a->text + prefix)) {
        return 0;
      }
    }
    if (m != f->entry) {
      size_t length = strlen(m->path + prefix) + 65;
      if (length > SIZE_MAX - size) {
        return 0;
      }
      size += length;
    }
  }
  if (size == 1) {
    return 1;
  }
  char *out = script->inputs = source_alloc(source->arena, size);
  for (SourceModule *m = f->modules; m; m = m->next) {
    if (m != f->entry) {
      PythonCacheEntry syntax = {0};
      if (!python_syntax_read(&m->source, &syntax)) {
        return 0;
      }
      const char *name = m->path + prefix;
      size_t n = strlen(name) + 1;
      memcpy(out, name, n);
      out += n;
      zx_sha256_hex(m->source.text, m->source.length, out);
      out += 64;
    }
  }
  *out = 0;
  script->length = size;
  return 1;
}

/* Read regular source files through a stream so a concurrent truncate is
   a cache miss rather than a fault on a mapped page. */
static int unchanged_input(const char *path, const char *expected) {
  HostFileInfo info;
  if (host_stat(path, 0, &info) || info.kind != HOST_FILE) {
    return 0;
  }
  FILE *file = host_fopen(path, "rb");
  if (!file) {
    return 0;
  }
  char chunk[4096];
  ZxSha256 hash = zx_sha256_begin();
  size_t n;
  while ((n = fread(chunk, 1, sizeof chunk, file))) {
    zx_sha256_update(&hash, chunk, n);
  }
  int complete = !ferror(file);
  fclose(file);
  char digest[65];
  zx_sha256_finish(hash, digest);
  return complete && !memcmp(digest, expected, 64);
}

/* Require a matching warning-free parse and the compiler that provided
   the builtins. The key covers the grammar and interpreter identity too. */
static int script_entry(Source *source, PythonCacheEntry *cache) {
  PythonCacheEntry syntax = {0};
  if (!python_syntax_read(source, &syntax)) {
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
  CompilerImage empty = {0};
  if (!script_entry(source, &cache)) {
    return empty;
  }
  size_t length;
  char *bytes = python_cache_read(source->arena, &cache, &length);
  if (!bytes || length < 4) {
    return empty;
  }
  const char *end = bytes + length;
  if (!memcmp(bytes, "PY03", 4)) {
    bytes += 4;
    char *dir = source_text(source->arena, source->path, strlen(source->path));
    if (!host_parent(dir)) {
      return empty;
    }
    while (bytes < end && *bytes) {
      char *name_end = memchr(bytes, 0, end - bytes);
      if (!name_end || end - name_end < 65 || !sibling("", 0, bytes) ||
          !unchanged_input(package_path(source->arena, dir, bytes), name_end + 1)) {
        return empty;
      }
      bytes = name_end + 65;
    }
    if (bytes == end) {
      return empty;
    }
    bytes++;
  }
  if (end - bytes < 4 || memcmp(bytes, "ZX03", 4)) {
    return empty;
  }
  length = end - bytes;
  return (CompilerImage){(unsigned char *)bytes, length, length};
}

void python_write_script(PythonScript *script, CompilerImage image) {
  Source *source = &script->source;
  PythonCacheEntry cache = {0};
  if (!script_entry(source, &cache)) {
    return;
  }
  if (script->length) {
    if (script->length > SIZE_MAX - 4 || image.length > SIZE_MAX - 4 - script->length) {
      return;
    }
    size_t size = 4 + script->length + image.length;
    char *bytes = source_alloc(source->arena, size);
    memcpy(bytes, "PY03", 4);
    memcpy(bytes + 4, script->inputs, script->length);
    memcpy(bytes + 4 + script->length, image.data, image.length);
    image.data = (unsigned char *)bytes;
    image.length = size;
  }
  python_cache_write(source->arena, &cache, image.data, image.length);
}
#endif
