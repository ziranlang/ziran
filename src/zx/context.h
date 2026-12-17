#ifndef ZIRAN_ZX_CONTEXT_H
#define ZIRAN_ZX_CONTEXT_H
#include "runtime.h"

/* Port interface. A new stack starts at entry, which never returns. Switch
   saves the outgoing continuation at *save and resumes load. The two dispose
   functions release the owned stack and any caller-side state respectively. */
void zx_context_switch(void **save, void *load);

typedef struct {
  void *saved;
  void *stack;
} ZxContext;

void zx_context_create(ZxContext *, size_t size, size_t guard, void (*entry)(void));
void zx_context_dispose(ZxContext *, size_t size);
void zx_context_dispose_caller(void *context);

typedef struct ZxThreadCall ZxThreadCall;

/* Holds the suspended execution, or its caller while the fiber runs. */
typedef struct {
  ZxContext context;
  void *caller, *protection;
  ZxFrame *frame;
  ZxStackChunk *stack, *base;
  ZxRoots *roots;
  unsigned depth;
  /* The fiber's own shadow stack in its runtime's linear memory. */
  ZxMemory *memory;
  uint32_t memory_stack, memory_limit, memory_bytes;
  uint32_t profile_span;
  ZxThreadCall *thread_call;
} ZxFiber;

void zx_fiber_resume(ZxRuntime *, ZxFiber *, void (*entry)(void));
void zx_fiber_yield(ZxFiber *);
void zx_fiber_mark(const ZxFiber *, void (*mark)(ZxValue));
void zx_fiber_dispose(ZxFiber *);
#endif
