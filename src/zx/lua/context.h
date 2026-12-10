#ifndef ZIRAN_ZX_LUA_CONTEXT_H
#define ZIRAN_ZX_LUA_CONTEXT_H
#include <stddef.h>

void zx_context_switch(void **save, void *load);
void *zx_context_make(void *stack, size_t size, void (*entry)(void));
void zx_context_free(void *context);
#endif
