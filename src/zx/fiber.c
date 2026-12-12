#include "lua/context.h"

#ifndef ZX_FIBER_STACK_BYTES
#define ZX_FIBER_STACK_BYTES (2u << 20)
#endif

#if ZX_FIBER_STACK_BYTES < 65536
#error "ZX_FIBER_STACK_BYTES must include space for the stack guard and execution"
#endif

void *zx_protection_swap(void *next);

static void swap_execution(ZxRuntime *r, ZxFiber *fiber) {
  ZxFrame *frame = r->frame;
  ZxStackChunk *stack = r->stack, *base = r->stack_base;
  ZxRoots *roots = r->roots;
  unsigned depth = r->depth;
  r->frame = fiber->frame;
  r->stack = fiber->stack;
  r->stack_base = fiber->base;
  r->roots = fiber->roots;
  r->depth = fiber->depth;
  fiber->frame = frame;
  fiber->stack = stack;
  fiber->base = base;
  fiber->roots = roots;
  fiber->depth = depth;
  fiber->protection = zx_protection_swap(fiber->protection);
}

void zx_fiber_resume(ZxRuntime *r, ZxFiber *fiber, void (*entry)(void)) {
  if (!fiber->context.saved) {
    zx_context_create(&fiber->context, ZX_FIBER_STACK_BYTES, 1u << 14, entry);
  }
  swap_execution(r, fiber);
  zx_context_switch(&fiber->caller, fiber->context.saved);
  swap_execution(r, fiber);
}

void zx_fiber_yield(ZxFiber *fiber) {
  zx_context_switch(&fiber->context.saved, fiber->caller);
}

void zx_fiber_mark(const ZxFiber *fiber, void (*mark)(ZxValue)) {
  for (ZxFrame *frame = fiber->frame; frame; frame = frame->parent) {
    mark(frame->closure);
    for (uint32_t i = 0; i < frame->nlocals; i++) {
      mark(frame->locals[i]);
    }
    for (uint32_t i = 0; i < frame->nregisters; i++) {
      mark(frame->registers[i]);
    }
  }
  for (ZxRoots *roots = fiber->roots; roots; roots = roots->parent) {
    for (size_t i = 0; i < roots->count; i++) {
      mark(roots->values[i]);
    }
  }
}

void zx_fiber_dispose(ZxFiber *fiber) {
  zx_context_dispose(&fiber->context, ZX_FIBER_STACK_BYTES);
  zx_context_dispose_caller(fiber->caller);
  zx_stack_dispose(fiber->base);
  *fiber = (ZxFiber){0};
}
