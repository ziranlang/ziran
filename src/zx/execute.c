#include "heap.h"
#include "lua_fast.h"
#include "loops.h"

ZxValue zx_interpret(ZxRuntime *r, ZxValue closure, const ZxValue *args, size_t argc) {
  const uint32_t index = closure.heap->function;
  ZxFrame frame = zx_frame(r, closure, args, argc);
  r->frame = &frame;
  uint64_t declined_loops = 0;
  uint64_t final_iterations = 0;
#define R(i) (*zx_frame_register(&frame, (i)))
#define S(i)                                                                           \
  ((i) < r->program.string_count ? r->program.strings[(i)]                             \
                                 : (zx_error("bad string reference"), zx_void()))
#define ZX_VALUE_COUNT(first, step)                                                    \
  (count > (first) ? 1 + (count - 1 - (first)) / (step) : 0)
#define ZX_COUNT(name) name##_count
#define ZX_VALUES(name, read, first, step)                                             \
  size_t ZX_COUNT(name) = ZX_VALUE_COUNT(first, step);                                 \
  ZxValue name[ZX_COUNT(name) ? ZX_COUNT(name) : 1];                                   \
  for (size_t i = 0; i < ZX_COUNT(name); i++)                                          \
  name[i] = read(a[(first) + i * (step)])
  for (uint32_t pc = 0; pc < r->program.functions[index].length; pc++) {
    /* Native calls can append functions (loadstring), so re-derive fn
       every iteration instead of holding a pointer across the loop. */
    const ZxFunction *fn = &r->program.functions[index];
    zx_heap_safepoint(r);
    const ZxInstruction *instruction = &fn->code[pc];
    const uint32_t *a = instruction->args;
    size_t count = instruction->count;
    if (instruction->op == ZX_OP_JUMP && a[0] < pc) {
      /* A collision only declines an optimization in this call. */
      uint64_t bit = UINT64_C(1) << (pc & 63);
      if (final_iterations & bit) {
        final_iterations &= ~bit;
      } else if (!(declined_loops & bit)) {
        if (zx_loop_batch(r, &frame, r->program.functions[index].code, a[0], pc)) {
          final_iterations |= bit;
        } else {
          declined_loops |= bit;
        }
      }
    }
    switch (instruction->op) {
#define ZX_INSTRUCTION(name, number, operands, ...)                                    \
  case number:                                                                         \
    __VA_ARGS__ break;
#include "instructions.def"
#undef ZX_INSTRUCTION
    default:
      zx_error("unknown instruction");
    }
  }
  zx_error("function has no return");
#undef R
#undef S
#undef ZX_VALUES
#undef ZX_COUNT
#undef ZX_VALUE_COUNT
}
