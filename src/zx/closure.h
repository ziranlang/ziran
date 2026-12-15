#ifndef ZIRAN_ZX_CLOSURE_H
#define ZIRAN_ZX_CLOSURE_H
#include "runtime.h"

/* Function properties in header.data are traced heap objects. The result
 * type selects a Lua scalar cache or a packed numeric plan. Neither owns GC
 * references. Store them on closures to keep other heap headers small. */
typedef struct {
  ZxHeap header;
  void *scalar_cache;
  ZxValue items[];
} ZxClosureHeap;

#endif
