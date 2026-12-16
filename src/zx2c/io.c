#include "emit.h"
#include "../platform/files.h"
#include "../zx/sha256.h"
#include <stdlib.h>
#include <string.h>

CompilerImage zx_read_stream(FILE *file, const char *format) {
  CompilerImage bytes = {0};
  unsigned char block[16384];
  size_t n;
  while ((n = fread(block, 1, sizeof block, file))) {
    if (n > SIZE_MAX - bytes.length) {
      zx_error("input size overflow");
    }
    size_t length = bytes.length + n;
    if (length > bytes.capacity) {
      size_t capacity = length > SIZE_MAX / 2 ? length : length * 2;
      void *p = realloc(bytes.data, capacity);
      if (!p) {
        zx_error("out of memory");
      }
      bytes.data = p;
      bytes.capacity = capacity;
    }
    memcpy(bytes.data + bytes.length, block, n);
    bytes.length = length;
  }
  if (ferror(file)) {
    zx_error("cannot read %s input", format);
  }
  return bytes;
}

/* Both translators must check identity before opening a C destination. */
FILE *zx_open_output(const char *input, const char *output) {
  if (input && output &&
      (!strcmp(input, output) || host_same_file(input, output) > 0)) {
    zx_error("input and C output must use distinct paths");
  }
  FILE *out = output ? host_fopen(output, "wb") : stdout;
  if (!out) {
    zx_error("cannot open output %s", output);
  }
  setvbuf(out, NULL, _IOFBF, 1024 * 1024);
  return out;
}

void zx_finish_output(FILE *out) {
  int failed = ferror(out);
  if ((out == stdout ? fflush(out) : fclose(out)) || failed) {
    zx_error("cannot finish compiler output");
  }
}

/* Profiles and native bindings identify the exact verified graph. */
void zx2c_write(const ZxProgram *program, FILE *source, int functions_only,
                CompilerImage image) {
  char digest[65];
  zx_sha256_hex((const char *)image.data, image.length, digest);
  unsigned char *compiled = compiler_native_selection(program, digest);
  compiler_emit_native(source, program, functions_only, compiled, image, digest);
  free(compiled);
}
