#include "../platform/files.h"
/* Selects which functions a native build compiles from an entry-count profile
   of the exact same ZX image. Unselected functions stay bytecode. */
#define _POSIX_C_SOURCE 200809L
#include "../zx2c/emit.h"
#include "../zx/sha256.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "../platform/compat.h"

static void profile_line(FILE *in, char **line, size_t *capacity) {
  ssize_t length = getline(line, capacity, in);
  if (length < 0 && !ferror(in)) {
    zx_error("native profile ends before listing every function");
  }
  if (length <= 0 || length > 1024 || (*line)[length - 1] != '\n' ||
      memchr(*line, 0, (size_t)length)) {
    zx_error("invalid native profile line");
  }
  (*line)[length - 1] = 0;
}

static int profile_number(const char *text, char **end, unsigned long long *value) {
  if (*text < '0' || *text > '9') {
    return 0;
  }
  errno = 0;
  *value = strtoull(text, end, 10);
  return !errno;
}

static unsigned char *read_profile(const ZxProgram *program, const char *path) {
  FILE *in = host_fopen(path, "r");
  if (!in) {
    zx_error("cannot read native profile: %s", path);
  }
  char *line = NULL;
  size_t capacity = 0;
  profile_line(in, &line, &capacity);
  if (strcmp(line, "# ziran-native-counts-v1")) {
    zx_error("unsupported native profile format: %s", path);
  }

  CompilerImage image = compiler_image(program, 0);
  char digest[65], expected[96];
  zx_sha256_hex((const char *)image.data, image.length, digest);
  free(image.data);
  snprintf(expected, sizeof expected, "# image-sha256\t%s", digest);
  profile_line(in, &line, &capacity);
  if (strcmp(line, expected)) {
    zx_error("native profile %s was recorded for a different ZX image", path);
  }
  profile_line(in, &line, &capacity);
  if (strcmp(line, "function_id\tentries")) {
    zx_error("native profile requires function_id and entries columns");
  }

  unsigned char *compiled =
      calloc(program->function_count ? program->function_count : 1, 1);
  if (!compiled) {
    zx_error("out of memory");
  }
  for (uint32_t i = 0; i < program->function_count; i++) {
    profile_line(in, &line, &capacity);
    char *end = NULL;
    unsigned long long id, count;
    if (!profile_number(line, &end, &id) || id != i || *end != '\t') {
      zx_error("native profile must list every function ID in order");
    }
    const char *entries = end + 1;
    if (!profile_number(entries, &end, &count) || *end) {
      zx_error("invalid native profile entry count for function %u", i);
    }
    compiled[i] = count != 0;
  }
  if (fgetc(in) != EOF || ferror(in) || fclose(in)) {
    zx_error("native profile has extra rows or cannot be read completely");
  }
  free(line);
  return compiled;
}

unsigned char *compiler_native_selection(const ZxProgram *program) {
  const char *path = getenv("ZIRAN_NATIVE_PROFILE");
  if (!path) {
    return NULL;
  }
  if (!*path) {
    zx_error("ZIRAN_NATIVE_PROFILE must name a profile file when set");
  }
  return read_profile(program, path);
}

#ifdef __linux__
#include "../zx/aot_profile.h"

/* PGO always compiles the complete program. Bind counts to verified ZX03
   bytes, independently of the older selective native compiler's format. */
signed char *compiler_aot_profile(const ZxProgram *program, const char *digest,
                                  char profile_digest[65]) {
  const char *path = getenv("ZIRAN_ZX03_PROFILE");
  if (!path) {
    return NULL;
  }
  FILE *in = host_fopen(path, "rb");
  if (!in) {
    zx_error("cannot read ZX03 AOT training profile: %s", path);
  }
  char abi[65], *line = NULL;
  zx_profile_abi(abi);
  const char *header[] = {ZX_AOT_PROFILE_HEADER, digest, abi};
  ZxSha256 hash = zx_sha256_begin();
  size_t capacity = 0;
  for (size_t i = 0; i < sizeof header / sizeof *header; ++i) {
    profile_line(in, &line, &capacity);
    if (strcmp(line, header[i])) {
      zx_error("ZX03 AOT profile format, image or ABI mismatch: %s", path);
    }
    zx_sha256_update(&hash, line, strlen(line));
    zx_sha256_update(&hash, "\n", 1);
  }
  signed char *heat = calloc(program->function_count ? program->function_count : 1, 1);
  if (!heat) {
    zx_error("out of memory");
  }
  int observed = 0;
  for (uint32_t i = 0; i < program->function_count; ++i) {
    profile_line(in, &line, &capacity);
    char *end;
    unsigned long long id, count;
    if (!profile_number(line, &end, &id) || id != i || *end != '\t' ||
        !profile_number(end + 1, &end, &count) || *end || count > UINT64_MAX) {
      zx_error("invalid ZX03 AOT profile row for function %u", i);
    }
    observed |= count != 0;
    heat[i] = count >= 1024 ? 1 : count ? 0 : -1;
    zx_sha256_update(&hash, line, strlen(line));
    zx_sha256_update(&hash, "\n", 1);
  }
  if (!observed || fgetc(in) != EOF || ferror(in) || fclose(in)) {
    zx_error("empty or incomplete ZX03 AOT profile or extra rows: %s", path);
  }
  free(line);
  zx_sha256_finish(hash, profile_digest);
  return heat;
}
#endif
