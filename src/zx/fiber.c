#include "context.h"
#include "memory.h"
#ifdef ZIRAN_POSIX_RUNNER
#include "execution_profile.h"
#endif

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
  ZxMemory *m = &r->memory;
  uint32_t memory_stack = m->stack, memory_limit = m->stack_limit;
  uint32_t memory_bytes = m->stack_bytes;
  r->frame = fiber->frame;
  r->stack = fiber->stack;
  r->stack_base = fiber->base;
  r->roots = fiber->roots;
  r->depth = fiber->depth;
  m->stack = fiber->memory_stack;
  m->stack_limit = fiber->memory_limit;
  m->stack_bytes = fiber->memory_bytes;
  fiber->frame = frame;
  fiber->stack = stack;
  fiber->base = base;
  fiber->roots = roots;
  fiber->depth = depth;
  fiber->memory_stack = memory_stack;
  fiber->memory_limit = memory_limit;
  fiber->memory_bytes = memory_bytes;
  fiber->protection = zx_protection_swap(fiber->protection);
#ifdef ZIRAN_POSIX_RUNNER
  ZxModuleTrace *trace = zx_module_trace(r);
  if (trace) {
    fiber->profile_span = zx_module_switch(trace, fiber->profile_span);
  }
#endif
}

struct ZxThreadCall {
  void (*function)(void *);
  void *argument;
};

static _Thread_local ZxFiber *running;

void zx_call_on_thread_stack(void (*function)(void *), void *argument);

void zx_fiber_resume(ZxRuntime *r, ZxFiber *fiber, void (*entry)(void)) {
  if (!fiber->context.saved) {
    zx_context_create(&fiber->context, ZX_FIBER_STACK_BYTES, 1u << 14, entry);
    fiber->memory = &r->memory;
    fiber->memory_bytes = ZX_MEMORY_FIBER_STACK;
  }
  ZxFiber *parent = running;
  swap_execution(r, fiber);
  running = fiber;
  zx_context_switch(&fiber->caller, fiber->context.saved);
  while (fiber->thread_call) {
    ZxThreadCall *call = fiber->thread_call;
    running = parent;
    zx_call_on_thread_stack(call->function, call->argument);
    running = fiber;
    fiber->thread_call = NULL;
    zx_context_switch(&fiber->caller, fiber->context.saved);
  }
  running = parent;
  swap_execution(r, fiber);
}

/* Hosts such as Android's Java runtime reject calls made on a fiber stack.
   Run the function on the thread's own stack, then continue the fiber. */
void zx_call_on_thread_stack(void (*function)(void *), void *argument) {
  ZxFiber *fiber = running;
  if (!fiber) {
    function(argument);
    return;
  }
  ZxThreadCall call = {function, argument};
  fiber->thread_call = &call;
  zx_context_switch(&fiber->context.saved, fiber->caller);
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
  if (fiber->memory_limit) {
    zx_memory_free(fiber->memory, fiber->memory_limit);
  }
  zx_context_dispose(&fiber->context, ZX_FIBER_STACK_BYTES);
  zx_context_dispose_caller(fiber->caller);
  zx_stack_dispose(fiber->base);
  *fiber = (ZxFiber){0};
}
