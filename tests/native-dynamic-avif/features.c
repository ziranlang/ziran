/* Capability boundaries complement the real provider and pixel regression. */
#include "../../src/compiler/codegen/native/native_emit.h"
#include "../../src/zx/opcodes.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Embedded image loading is outside this focused linked-program unit test. */
void zx_load(ZxRuntime *r, const unsigned char *bytes, size_t length) {
  (void)r;
  (void)bytes;
  (void)length;
  abort();
}

void zx_dispose(ZxRuntime *r) {
  (void)r;
  abort();
}

void zx_error(const char *format, ...) {
  (void)format;
  abort();
}

enum { EMPTY, C_INIT, PICTURE, CANVAS, DRAWING, CLASS, TAG, PROPS, CHILDREN, TEXTS };

static ZxValue text(const char *source) {
  ZxHeap *heap = calloc(1, sizeof *heap);
  heap->length = strlen(source);
  heap->text = calloc(heap->length + 1, sizeof *heap->text);
  for (size_t i = 0; i < heap->length; i++) {
    heap->text[i] = (unsigned char)source[i];
  }
  return (ZxValue){ZX_STRING, .heap = heap};
}

/* A view in one C module names ELEMENT and calls a helper that the linker kept in
 * another module. The helper reaches the element builder only after DEPTH more calls,
 * and the builder calls back, as recursive components do. */
static unsigned nested(uint32_t element, uint32_t depth) {
  static const char *const names[TEXTS] = {"",        "__c_init",  "img", "threeCanvas",
                                           "svg",     "className", "tag", "props",
                                           "children"};

  enum { INIT, VIEW, HELPERS, MOST = 8 };

  ZxValue strings[TEXTS];
  for (int i = 0; i < TEXTS; i++) {
    strings[i] = text(names[i]);
  }
  uint32_t named[] = {0, element}, class_key[] = {0, CLASS}, call[MOST][2],
           builder[] = {0, TAG, 0, PROPS, 0, CHILDREN, 0}, back[] = {0, HELPERS};
  ZxInstruction code[MOST][2] = {0};
  ZxFunction functions[MOST] = {[INIT] = {.name = C_INIT}};
  uint32_t last = HELPERS + depth;
  assert(last < MOST);
  for (uint32_t i = VIEW; i <= last; i++) {
    call[i][0] = 0;
    call[i][1] = i + 1;
    code[i][0] = (ZxInstruction){
        .op = ZX_OP_STRING, .count = 2, .args = i == VIEW ? named : class_key};
    code[i][1] = (ZxInstruction){
        .op = i % 2 ? ZX_OP_DIRECT : ZX_OP_CLOSURE, .count = 2, .args = call[i]};
    functions[i] = (ZxFunction){
        .module = i == VIEW ? 0 : 1, .length = 2, .registers = 1, .code = code[i]};
  }
  code[last][0] = (ZxInstruction){.op = ZX_OP_OBJECT, .count = 7, .args = builder};
  code[last][1] = (ZxInstruction){.op = ZX_OP_DIRECT, .count = 2, .args = back};
  ZxModule modules[] = {{.init = INIT}, {.init = INIT}};
  ZxProgram program = {.strings = strings,
                       .string_count = TEXTS,
                       .modules = modules,
                       .module_count = 2,
                       .functions = functions,
                       .function_count = last + 1,
                       .view = VIEW};
  unsigned flags = compiler_ui_features(&program);
  for (int i = 0; i < TEXTS; i++) {
    free(strings[i].heap->text);
    free(strings[i].heap);
  }
  return flags;
}

int main(void) {
  for (uint32_t depth = 0; depth < 5; depth++) {
    assert(nested(PICTURE, depth) & COMPILER_UI_IMAGES);
    assert(!(nested(PICTURE, depth) & COMPILER_UI_3D));
    assert(nested(CANVAS, depth) & COMPILER_UI_3D);
    assert(nested(DRAWING, depth) & COMPILER_UI_SVG);
    /* A program without pictures doesn't get the picture part. */
    assert(!(nested(CLASS, depth) & (COMPILER_UI_IMAGES | COMPILER_UI_3D)));
  }
  uint16_t assets[] = {'a', 's', 's', 'e', 't', 's'};
  uint16_t decoder[] = {'a', 'v', 'i', 'f', '.', 'd', 'e', 'c', 'o', 'd', 'e'};
  uint16_t unrelated[] = {'o', 't', 'h', 'e', 'r'};
  ZxHeap heaps[] = {{.text = assets, .length = 6},
                    {.text = decoder, .length = 11},
                    {.text = unrelated, .length = 5}};
  ZxValue strings[] = {{ZX_STRING, .heap = &heaps[0]},
                       {ZX_STRING, .heap = &heaps[1]},
                       {ZX_STRING, .heap = &heaps[2]}};
  uint32_t args[] = {0, 0};
  ZxInstruction instruction = {.op = ZX_OP_SERVICE, .count = 2, .args = args};
  ZxFunction function = {.length = 1, .registers = 1, .code = &instruction};
  ZxProgram program = {.strings = strings,
                       .string_count = 3,
                       .functions = &function,
                       .function_count = 1,
                       .view = 0};
  unsigned images = COMPILER_UI_IMAGES | COMPILER_UI_AVIF;
  assert((compiler_ui_features(&program) & images) == images);
  instruction.op = ZX_OP_VALUE_SERVICE;
  assert((compiler_ui_features(&program) & images) == images);
  instruction.op = ZX_OP_NATIVE;
  args[1] = 1;
  assert((compiler_ui_features(&program) & images) == images);
  program.view = -1;
  assert(compiler_ui_features(&program) == 0);
  instruction.op = ZX_OP_SERVICE;
  args[1] = 0;
  assert(compiler_ui_features(&program) == 0);
  program.view = 0;
  args[1] = 2;
  assert((compiler_ui_features(&program) & images) == 0);
  instruction.op = ZX_OP_NATIVE;
  assert((compiler_ui_features(&program) & images) == 0);
  program.function_count = 0;
  ZxResource resource = {.mime = "image/avif"};
  program.resources = &resource;
  program.resource_count = 1;
  assert((compiler_ui_features(&program) & images) == images);
  resource.mime = "image/webp";
  assert((compiler_ui_features(&program) & images) == COMPILER_UI_IMAGES);
  puts("PASS elements behind any number of C calls, dynamic assets, explicit decoder, "
       "static MIME and headless capability "
       "boundaries");
}
