#ifndef ZIRAN_COMPILER_ENCODE_H
#define ZIRAN_COMPILER_ENCODE_H
#include "../zx/runtime.h"

typedef struct {
  unsigned char *data;
  size_t length, capacity;
} CompilerImage;

CompilerImage zx_encode_graph(const ZxProgram *, ZxRuntime *, ZxValue android);

#endif
