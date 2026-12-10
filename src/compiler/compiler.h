#ifndef ZIRAN_COMPILER_H
#define ZIRAN_COMPILER_H
#include "../zx/runtime.h"

typedef struct {
  unsigned char *data;
  size_t length, capacity;
} CompilerImage;

CompilerImage compiler_image(const ZxProgram *, int native_metadata);
void compiler_emit_native(FILE *, const ZxProgram *, int functions_only);
void compiler_emit_native_counts(FILE *, const ZxProgram *);

enum {
  COMPILER_UI_IMAGES = 1,
  COMPILER_UI_AVIF = 2,
  COMPILER_UI_SVG = 4,
  COMPILER_UI_3D = 8
};

unsigned compiler_ui_features(const ZxProgram *);
#endif
