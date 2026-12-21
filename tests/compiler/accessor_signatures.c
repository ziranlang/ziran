/* Exercise production accessor emission and the checked runtime reader. */
#include "compiler/codegen/encode.h"
#include "zx/opcodes.h"
#include "zx/ops01.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#define INST(opcode, ...)                                                              \
  (ZxInstruction) {                                                                    \
    .op = opcode, .count = sizeof((uint32_t[]){__VA_ARGS__}) / sizeof(uint32_t),       \
    .args = (uint32_t[]) {                                                             \
      __VA_ARGS__                                                                      \
    }                                                                                  \
  }

static void check(unsigned result) {
  ZxRuntime strings = {0};
  ZxValue names[] = {zx_utf8(&strings, "owner"), zx_utf8(&strings, "caller"),
                     zx_utf8(&strings, "init"), zx_utf8(&strings, "early")};
  ZxInstruction owner[] = {INST(ZX_OP_UNDEFINED, 0), INST(ZX_OP_RETURN, 0)};
  ZxInstruction early[] = {INST(ZX_OP_UNDEFINED, 0), INST(ZX_OP_RETURN, 0)};
  ZxInstruction typed = INST(ZX_OP_TYPED_CONST, 0, result, 0, 0);
  if (result != ZX01_VOID && result != ZX01_DYN) {
    early[0] = typed;
  }
  ZxInstruction caller[] = {
      INST(ZX_OP_CLOSURE, 0, 1),            /* Keep the early signature reachable. */
      INST(ZX_OP_NUMBER, 1, 0, 0x40450000), /* 42 */
      INST(ZX_OP_GLOBAL_SET, 0, 0, 1),
      INST(ZX_OP_GLOBAL_GET, 2, 0, 0),
      INST(ZX_OP_GLOBAL_SET, 1, 0, 2),
      INST(ZX_OP_RETURN, 2)};
  ZxFunction functions[] = {
      {.module = 0, .name = 2, .registers = 1, .length = 2, .code = owner},
      {.module = 0,
       .name = 3,
       .registers = 1,
       .length = 2,
       .code = early,
       .result = ZX01_TYPED_TAG | result},
      {.module = 1, .name = 2, .registers = 3, .length = 6, .code = caller}};
  ZxModule modules[] = {{.id = 0, .init = 0, .slots = 1},
                        {.id = 1, .init = 2, .slots = 1}};
  ZxProgram program = {.strings = names,
                       .string_count = 4,
                       .functions = functions,
                       .function_count = 3,
                       .modules = modules,
                       .module_count = 2,
                       .root = 1,
                       .entry = -1,
                       .view = -1};
  CompilerImage image = zx_encode_graph(&program, NULL, zx_void());
  ZxRuntime checked = {0};
  zx_load(&checked, image.data, image.length);
  assert(checked.program.function_count == 5); /* One getter and one setter. */
  zx_initialize(&checked);
  ZxValue value = checked.program.modules[1].globals[0];
  assert(value.type == ZX_NUMBER && value.number == 42);
  zx_dispose(&checked);
  free(image.data);
  zx_dispose(&strings);
}

int main(void) {
  unsigned results[] = {ZX01_VOID, ZX01_I32, ZX01_F32, ZX01_F64, ZX01_DYN};
  for (unsigned i = 0; i < sizeof results / sizeof *results; ++i) {
    check(results[i]);
  }
  puts("PASS accessor signatures: void, i32, f32, f64 and dyn candidates; "
       "getter/setter execution");
}
