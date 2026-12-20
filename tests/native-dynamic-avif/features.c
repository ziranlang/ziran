/* Capability boundaries complement the real provider and pixel regression. */
#include "../../src/compiler/codegen/native/native_emit.h"
#include "../../src/zx/opcodes.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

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

int main(void) {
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
  puts("PASS dynamic assets, explicit decoder, static MIME and headless capability "
       "boundaries");
}
