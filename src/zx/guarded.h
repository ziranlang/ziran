#ifndef ZIRAN_ZX_GUARDED_H
#define ZIRAN_ZX_GUARDED_H
#include "heap.h"
#include "guard_ids.h"
#include <math.h>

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
    const ZxHeap *h = args[0].heap;
    double x = args[1].number;
    if (x < 0) {
      x += h->length;
    }
    if (!h->data && !h->array_prototype && x >= 0 && x < h->length && (size_t)x == x &&
        h->items[(size_t)x].type != ZX_VOID) {
      return h->items[(size_t)x];
    }
  }
  if (n == 3 && args[1].type == ZX_NUMBER && args[2].type == ZX_NUMBER) {
    double x = args[1].number, y = args[2].number, value;
    switch (op) {
    case ZX_GUARD_ADD:
      value = x + y;
      break;
    case ZX_GUARD_SUB:
      value = x - y;
      break;
    case ZX_GUARD_MUL:
      value = x * y;
      break;
    case ZX_GUARD_DIV:
    case ZX_GUARD_FLOOR_DIV:
    case ZX_GUARD_FLOOR_MOD:
      if (!y) {
        goto slow;
      }
      value = x / y;
      if (op != ZX_GUARD_DIV) {
        value = floor(value);
      }
      if (op == ZX_GUARD_FLOOR_MOD) {
        value = x - value * y;
      }
      return (ZxValue){ZX_NUMBER, value, NULL};
    case ZX_GUARD_EQ:
      return (ZxValue){ZX_BOOLEAN, x == y, NULL};
    case ZX_GUARD_NE:
      return (ZxValue){ZX_BOOLEAN, x != y, NULL};
    case ZX_GUARD_LT:
      return (ZxValue){ZX_BOOLEAN, x < y, NULL};
    case ZX_GUARD_LE:
      return (ZxValue){ZX_BOOLEAN, x <= y, NULL};
    case ZX_GUARD_GT:
      return (ZxValue){ZX_BOOLEAN, x > y, NULL};
    case ZX_GUARD_GE:
      return (ZxValue){ZX_BOOLEAN, x >= y, NULL};
    default:
      goto slow;
    }
    /* Large integral results may require promotion to arbitrary precision. */
    if (fabs(value) <= 9007199254740991.0) {
      return (ZxValue){ZX_NUMBER, value, NULL};
    }
  }
slow:
  zx_heap_safepoint(r);
  return zx_call(r, fn, args, n);
}
#endif
