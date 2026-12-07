#include "runtime.h"
#include <string.h>
ZxValue zx_interpret(ZxRuntime *r, ZxValue closure, const ZxValue *args,
                     size_t argc) {
  ZxFunction *fn = &r->program.functions[closure.heap->function];
  ZxFrame frame = zx_frame(r, closure, args, argc);
  r->frame = &frame;
#define R(i) (*zx_register(&frame, (i)))
#define S(i)                                                                   \
  ((i) < r->program.string_count                                               \
       ? r->program.strings[(i)]                                               \
       : (zx_error("bad string reference"), zx_void()))
  for (uint32_t pc = 0; pc < fn->length; pc++) {
    zx_safepoint(r);
    const ZxInstruction *instruction = &fn->code[pc];
    const uint32_t *a = instruction->args;
    size_t count = instruction->count;
    switch (instruction->op) {
#define ZX_INSTRUCTION(name, number, operands, ...) case number: __VA_ARGS__ break;
#include "instructions.def"
#undef ZX_INSTRUCTION
    default:
      zx_error("unknown instruction");
    }
  }
  zx_error("function has no return");
#undef R
#undef S
}
