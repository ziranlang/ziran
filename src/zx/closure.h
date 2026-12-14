#ifndef ZIRAN_ZX_CLOSURE_H
#define ZIRAN_ZX_CLOSURE_H
#include "runtime.h"

/* Function properties in header.data are traced heap objects. Scalar Lua
 * memoization owns a separate allocation containing no GC references. Keep
 * that storage on closures rather than enlarging every heap allocation. */
typedef struct {
  ZxHeap header;
  void *scalar_cache;
  ZxValue items[];
} ZxClosureHeap;

#endif
