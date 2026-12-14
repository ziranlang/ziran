#ifndef ZX_ENCODE_H
#define ZX_ENCODE_H
#include "runtime.h"

typedef struct {
  unsigned char *data;
  size_t length, capacity;
} CompilerImage;

CompilerImage compiler_image(const ZxProgram *, int native_metadata);
CompilerImage compiler_native_image(const ZxProgram *, const unsigned char *compiled);

#endif
