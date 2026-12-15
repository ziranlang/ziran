#ifndef ZIRAN_ZX_GUARDED_H
#define ZIRAN_ZX_GUARDED_H
#include "heap.h"
#include "guard_ids.h"
#include <math.h>

/* Steps of a pure numeric loop and individual guarded operations share the
   same arithmetic, including the exact point at which integers widen. */
static inline int zx_guard_number(unsigned op, double x, double y, double *value) {
  switch (op) {
  case ZX_GUARD_ADD:
    *value = x + y;
    break;
  case ZX_GUARD_SUB:
    *value = x - y;
    break;
  case ZX_GUARD_MUL:
    *value = x * y;
    break;
  case ZX_GUARD_DIV:
    if (!y) {
      return 0;
    }
    *value = x / y;
    return 1;
  case ZX_GUARD_FLOOR_DIV:
    if (!y) {
      return 0;
    }
    *value = floor(x / y);
    return 1;
  case ZX_GUARD_FLOOR_MOD:
    if (!y) {
      return 0;
    }
    *value = x - floor(x / y) * y;
    return 1;
  case ZX_GUARD_EQ:
    *value = x == y;
    return 1;
  case ZX_GUARD_NE:
    *value = x != y;
    return 1;
  case ZX_GUARD_LT:
    *value = x < y;
    return 1;
  case ZX_GUARD_LE:
    *value = x <= y;
    return 1;
  case ZX_GUARD_GT:
    *value = x > y;
    return 1;
  case ZX_GUARD_GE:
    *value = x >= y;
    return 1;
  case ZX_TRACE_PLAIN + 0:
    *value = x + y;
    return 1;
  case ZX_TRACE_PLAIN + 1:
    *value = x - y;
    return 1;
  case ZX_TRACE_PLAIN + 2:
    *value = x * y;
    return 1;
  case ZX_TRACE_PLAIN + 3:
    *value = x / y;
    return 1;
  default:
    return 0;
  }
  return fabs(*value) <= 9007199254740991.0;
}

static inline const ZxValue *zx_guard_element(const ZxHeap *h, double x) {
  if (x < 0) {
    x += h->length;
  }
  if (!h->data && !h->array_prototype && x >= 0 && x < h->length && (size_t)x == x &&
      h->items[(size_t)x].type != ZX_VOID) {
    return h->items + (size_t)x;
  }
  return NULL;
}

static inline int zx_guard_numeric_element(const ZxHeap *h, double x, double *out) {
  const ZxValue *item = zx_guard_element(h, x);
  if (!item || item->type != ZX_NUMBER) {
    return 0;
  }
  *out = item->number;
  return 1;
}

/* Both execution engines use the same guard. The function and operands are
   already evaluated in source order. A miss runs the full language operation
   on those exact values, without repeating a read or a user callback. */
static inline ZxValue zx_guarded(ZxRuntime *r, unsigned op, ZxValue fn,
                                 const ZxValue *args, size_t n) {
  if (op == ZX_GUARD_TRUTH && n == 1 &&
      (args[0].type == ZX_BOOLEAN || args[0].type == ZX_NUMBER)) {
    double x = args[0].number;
    return (ZxValue){ZX_BOOLEAN, x != 0 && !isnan(x), NULL};
  }
  if (op == ZX_GUARD_INDEX && n == 2 && args[0].type == ZX_ARRAY &&
      args[1].type == ZX_NUMBER) {
    const ZxValue *v = zx_guard_element(args[0].heap, args[1].number);
    if (v) {
      return *v;
    }
  }
  double value;
  if (n == 3 && op <= ZX_GUARD_GE && args[1].type == ZX_NUMBER &&
      args[2].type == ZX_NUMBER &&
      zx_guard_number(op, args[1].number, args[2].number, &value)) {
    return (ZxValue){op >= ZX_GUARD_EQ ? ZX_BOOLEAN : ZX_NUMBER, value, NULL};
  }
  zx_heap_safepoint(r);
  return zx_call(r, fn, args, n);
}
#endif
