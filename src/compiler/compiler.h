#ifndef ZIRAN_COMPILER_H
#define ZIRAN_COMPILER_H
#include "../zx/runtime.h"

typedef struct {
  unsigned char *data;
  size_t length, capacity;
} CompilerImage;

CompilerImage compiler_image(const ZxProgram *, int native_metadata);
void compiler_emit_native(FILE *, const ZxProgram *, int functions_only);
int compiler_uses_element(const ZxProgram *, const char *);
int compiler_uses_mime(const ZxProgram *, const char *mime);
#endif
