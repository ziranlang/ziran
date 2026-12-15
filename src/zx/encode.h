#ifndef ZX_ENCODE_H
#define ZX_ENCODE_H
#include "runtime.h"

typedef struct {
  unsigned char *data;
  size_t length, capacity;
} CompilerImage;

CompilerImage zx_encode_graph(const ZxProgram *, ZxRuntime *, ZxValue android);

#endif
