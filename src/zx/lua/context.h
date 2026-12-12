#ifndef ZIRAN_ZX_LUA_CONTEXT_H
#define ZIRAN_ZX_LUA_CONTEXT_H
#include "../runtime.h"

void zx_context_switch(void **save, void *load);

typedef struct {
  void *saved;
  void *stack;
} ZxContext;

void zx_context_create(ZxContext *, size_t size, size_t guard, void (*entry)(void));
void zx_context_dispose(ZxContext *, size_t size);
void zx_context_dispose_caller(void *context);

/* Holds the suspended execution, or its caller while the fiber runs. */
typedef struct {
  ZxContext context;
  void *caller, *protection;
  ZxFrame *frame;
  ZxStackChunk *stack, *base;
  ZxRoots *roots;
  unsigned depth;
} ZxFiber;

void zx_fiber_resume(ZxRuntime *, ZxFiber *, void (*entry)(void));
void zx_fiber_yield(ZxFiber *);
void zx_fiber_mark(const ZxFiber *, void (*mark)(ZxValue));
void zx_fiber_dispose(ZxFiber *);
#endif
