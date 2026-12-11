#ifndef ZIRAN_ZX_LUA_CONTEXT_H
#define ZIRAN_ZX_LUA_CONTEXT_H
#include <stddef.h>

void zx_context_switch(void **save, void *load);

typedef struct {
  void *saved;
  void *stack;
} ZxContext;

void zx_context_create(ZxContext *, size_t size, size_t guard, void (*entry)(void));
void zx_context_dispose(ZxContext *, size_t size);
void zx_context_dispose_caller(void *context);
#endif
