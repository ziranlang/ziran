#include "zx/heap.h"

/* Observe the actual closure dispatch in the linked export. Forward every call
 * unchanged, including runtime calls unrelated to the pointer table. */
void __real_zx_native_bind(ZxRuntime *);
void __real_zx_ir_call(void *, ZxValue *, const ZxValue *, const ZxValue *, uint32_t);
void __real_zx_dispose(ZxRuntime *);

static ZxRuntime *runtime;
static unsigned calls, next;
static const int operations[] = {OP_IDS};

void __wrap_zx_native_bind(ZxRuntime *r) {
  __real_zx_native_bind(r);
  runtime = r;
}

void __wrap_zx_ir_call(void *ctx, ZxValue *result, const ZxValue *callee,
                       const ZxValue *args, uint32_t count) {
  if (callee->type == ZX_FUNCTION && callee->heap->builtin == ZX_HEAP_CLOSURE) {
    unsigned id = callee->heap->function;
    if (id < sizeof operations / sizeof operations[0] && operations[id] >= 0) {
      ZxFunction *fn = &runtime->program.functions[id];
      if (!fn->native || fn->native == zx_interpret || count != 2 ||
          args[1].type != ZX_NUMBER) {
        __builtin_trap();
      }
      if (calls == 0) {
        if (!(args[1].number >= 0 && args[1].number <= 255)) {
          __builtin_trap();
        }
        next = (unsigned)args[1].number & 3;
      }
      if (operations[id] != (int)next) {
        __builtin_trap();
      }
      next = (next + 1) & 3;
      calls++;
    }
  }
  __real_zx_ir_call(ctx, result, callee, args, count);
}

void __wrap_zx_dispose(ZxRuntime *r) {
  if (r != runtime || calls != 2) {
    __builtin_trap();
  }
  __real_zx_dispose(r);
}
