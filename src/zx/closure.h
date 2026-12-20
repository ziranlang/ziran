#ifndef ZIRAN_ZX_CLOSURE_H
#define ZIRAN_ZX_CLOSURE_H
#include "runtime.h"

/* Function properties in header.data are traced heap objects. The optional
 * scalar cache owns no GC references. Keep it on closures so other heap
 * headers stay small. */
typedef struct {
  ZxHeap header;
  void *scalar_cache;
  ZxValue items[];
} ZxClosureHeap;

#endif
