#include "emit.h"
#include <stdlib.h>
#include <string.h>

CompilerImage zx_read_stdin(const char *format) {
  CompilerImage bytes = {0};
  unsigned char block[16384];
  size_t n;
  while ((n = fread(block, 1, sizeof block, stdin))) {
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
  if (ferror(stdin)) {
    zx_error("cannot read %s input", format);
  }
  return bytes;
}

/* One selection controls both the generated bindings and the embedded image. */
void zx2c_write(const ZxProgram *program, FILE *source, int functions_only,
                FILE *metadata) {
  unsigned char *compiled = compiler_native_selection(program);
  compiler_emit_native(source, program, functions_only, compiled);
  if (ferror(source) || fflush(source)) {
    zx_error("cannot write native C output");
  }
  if (metadata) {
    CompilerImage image = compiler_native_image(program, compiled);
    if (fwrite(image.data, 1, image.length, metadata) != image.length ||
        fflush(metadata)) {
      zx_error("cannot write native metadata");
    }
    free(image.data);
  }
  free(compiled);
}
