#ifndef ZIRAN_ZX_GUARDED_H
#define ZIRAN_ZX_GUARDED_H
#include "heap.h"
#include "i32.h"
#include "guard_ids.h"
#include "numeric_views.h"
#include "lua_ops.h"
#include <math.h>
#include <string.h>

/* Nonzero batch results either replay the last iteration in the caller or
   commit all completed iterations. Both native and portable loops use this. */
enum { ZX_TRACE_REPLAY = 1, ZX_TRACE_COMMITTED = 2 };

#define ZX_TRACE_INLINE static inline

static inline double zx_scalar_constant(uint64_t bits) {
  double number;
  memcpy(&number, &bits, sizeof number);
  return number;
}

/* Internal numeric trace steps have an explicit bounded binary64 domain.
   A domain miss exits before committing; it never chooses a language operation
   or changes a value representation. Compatibility calls own those decisions. */
ZX_TRACE_INLINE int zx_guard_number(unsigned op, double x, double y, double *value) {
  switch (op) {
  case ZX_GUARD_ADD:
    *value = x + y;
    break;
  case ZX_GUARD_SUB:
    *value = x - y;
    break;
  case ZX_GUARD_MUL:
    *value = x * y;
    if (!*value && signbit(*value)) {
      return 0;
    }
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
    return *value || !signbit(*value);
  case ZX_GUARD_FLOOR_MOD:
    if (!y) {
      return 0;
    }
    *value = x - floor(x / y) * y;
    return 1;
  case ZX_GUARD_BIT_AND:
  case ZX_GUARD_BIT_OR:
  case ZX_GUARD_BIT_XOR:
  case ZX_GUARD_LEFT_SHIFT:
  case ZX_GUARD_RIGHT_SHIFT: {
    /* Guard before conversion. Widening and negative shift diagnostics
       belong to the original callee. Never left-shift a signed C value. */
    if (!(fabs(x) <= 9007199254740991.0 && fabs(y) <= 9007199254740991.0) ||
        (int64_t)x != x || (int64_t)y != y) {
      return 0;
    }
    int64_t a = (int64_t)x, b = (int64_t)y;
    if (op <= ZX_GUARD_BIT_XOR) {
      *value = (double)(op == ZX_GUARD_BIT_AND  ? a & b
                        : op == ZX_GUARD_BIT_OR ? a | b
                                                : a ^ b);
    } else {
      if (b < 0 || b > 52) {
        return 0;
      }
      double scale = (double)(UINT64_C(1) << b);
      *value = op == ZX_GUARD_LEFT_SHIFT ? (double)a * scale : floor((double)a / scale);
    }
    break;
  }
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
  case ZX_GUARD_TRUTH:
    *value = x != 0 && !isnan(x);
    return 1;
  case ZX_TRACE_REMAINDER:
    *value = zx_number_remainder(x, y);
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

static inline ZxValue *zx_guard_element(const ZxHeap *h, double x) {
  if (!h->data && !h->array_prototype && x >= 0 && x < h->length && (size_t)x == x &&
      h->items[(size_t)x].type != ZX_VOID) {
    return h->items + (size_t)x;
  }
  return NULL;
}

ZxValue *zx_map_number(const ZxHeap *, double, int *);
void zx_map_undo_insert(ZxHeap *);

static inline int zx_trace_indexable(ZxValue v) {
  return v.type == ZX_ARRAY || zx_collection_kind(v) == ZX_BUILTIN_MAP;
}

static inline int zx_guard_numeric_element(const ZxHeap *h, double x, double *out) {
  const ZxValue *item =
      h->type == ZX_USERDATA ? zx_map_number(h, x, NULL) : zx_guard_element(h, x);
  if (!item || item->type != ZX_NUMBER) {
    return 0;
  }
  *out = item->number;
  return 1;
}

typedef struct {
  const unsigned char *data;
  size_t count;
  int range_checked;
} ZxTraceBytes;

/* Keep the complete range within exact binary64 integers. Fractional bounds
   are legal. Every executed integer i below end still lies inside the view. */
static inline void zx_trace_check_range(ZxTraceBytes *bytes, double start, double end) {
  bytes->range_checked = bytes->count <= UINT32_MAX && start >= 0 && start < end &&
                         end <= bytes->count && (size_t)start == start;
}

static inline int zx_trace_borrow_bytes(ZxValue source, ZxTraceBytes *bytes) {
  if (source.type != ZX_USERDATA || !zx_buffer_attached(zx_view_storage(source))) {
    return 0;
  }
  int kind = 0;
  bytes->data = zx_numeric_elements(source, &kind, &bytes->count);
  return bytes->data && bytes->count && kind == ZX_TA_U8;
}

ZX_TRACE_INLINE int zx_trace_read_byte(const ZxTraceBytes *bytes, double index,
                                       double *out) {
  /* The ordered bounds exclude NaN, infinity and negatives before conversion.
     A non-integral property must go through normal JS property lookup. */
  if (!bytes->range_checked &&
      (!(index >= 0 && index < bytes->count) || (size_t)index != index)) {
    return 0;
  }
  *out = bytes->data[(size_t)index];
  return 1;
}

ZxValue *zx_plain_field(ZxValue, ZxValue);

/* A full size_t count of signed 53-bit terms fits in these two limbs.
   Use unsigned arithmetic for both the carry and sign extension. */
typedef struct {
  uint64_t lo, hi;
} ZxAccumulator;

static inline void zx_accumulate(ZxAccumulator *a, int64_t x) {
  uint64_t before = a->lo;
  a->lo += (uint64_t)x;
  a->hi += (a->lo < before) - (x < 0);
}

ZxValue *zx_map_slot(ZxValue, ZxValue);
int zx_map_read(ZxValue, ZxValue, ZxValue *);
int zx_trace_map_method(ZxRuntime *, ZxValue, ZxValue, int);
int zx_mapping_binding(ZxRuntime *, ZxValue, ZxValue, int);
unsigned zx_mapping_prefix(ZxValue, const ZxHeap *, size_t, unsigned);
void zx_mapping_finish(ZxValue);
ZxValue zx_iterator_value(ZxRuntime *, ZxValue, ZxValue);
ZxValue *zx_iterator_values(ZxRuntime *, ZxValue, ZxValue);

static inline int zx_trace_next(const ZxValue *state, size_t cursor, double *out) {
  const ZxHeap *source = state[0].heap;
  if (cursor >= source->length || source->items[cursor].type != ZX_NUMBER) {
    return 0;
  }
  *out = source->items[cursor].number;
  return 1;
}

static inline int zx_trace_length_name(ZxValue key) {
  static const uint16_t text[] = {'l', 'e', 'n', 'g', 't', 'h'};
  return key.type == ZX_STRING && key.heap->length == 6 &&
         !memcmp(key.heap->text, text, sizeof text);
}

enum { ZX_TRACE_EXTRA = 16 };

/* Numeric captured bindings are extra loop inputs. An image can capture the
   same cell under two indices, in which case register renaming is unsound. */
static inline int zx_trace_cells(const ZxFrame *frame, unsigned mask, ZxValue **extra) {
  const ZxHeap *closure = frame->closure.heap;
  for (unsigned i = 0; mask >> i; ++i) {
    if (!(mask & (1u << i))) {
      continue;
    }
    if (i >= closure->length || closure->items[i].type != ZX_CELL) {
      return 0;
    }
    extra[i] = closure->items[i].heap->items;
    for (unsigned j = 0; j < i; ++j) {
      if ((mask & (1u << j)) && closure->items[i].heap == closure->items[j].heap) {
        return 0;
      }
    }
  }
  return 1;
}

int zx_call_binding(ZxRuntime *, ZxValue, unsigned, unsigned, unsigned);

/* A scalar call may elide a frame only when no hook or collection is due. */
static inline int zx_numeric_closure(const ZxRuntime *r) {
  if (r->depth >= 512 || r->lua_debug_event || r->heap_count > r->next_collection ||
      (r->next_collection_bytes && r->allocation_bytes >= r->next_collection_bytes)) {
    return 0;
  }
  return 1;
}

static inline int zx_dense_length(ZxValue v, double *out) {
  if (v.type == ZX_ARRAY && !v.heap->data && !v.heap->array_prototype) {
    *out = (double)v.heap->length;
    return 1;
  }
  return 0;
}

static inline int string_space(uint16_t unit) {
  return (unit >= 9 && unit <= 13) || unit == 0x20 || unit == 0xa0 || unit == 0x1680 ||
         (unit >= 0x2000 && unit <= 0x200a) || unit == 0x2028 || unit == 0x2029 ||
         unit == 0x202f || unit == 0x205f || unit == 0x3000 || unit == 0xfeff;
}

static inline int zx_get_name(ZxValue key) {
  static const uint16_t name[] = {'g', 'e', 't'};
  return key.type == ZX_STRING && key.heap->length == 3 &&
         !memcmp(key.heap->text, name, sizeof name);
}

/* A batch exits before allocation. Delay its last store until the following
   iteration has passed all guards. On exit ordinary execution reconstructs
   that last iteration, including its single store, from the saved registers. */
static inline int zx_trace_append(ZxHeap *list, ZxValue *pending, ZxValue value) {
  if (list->data || list->array_prototype || list->length >= list->capacity ||
      list->length >= UINT32_MAX) {
    return 0;
  }
  if (pending->type == ZX_NUMBER) {
    list->items[list->length++] = *pending;
  }
  *pending = value;
  return 1;
}

/* Only the iterator transport hint remains in the wire instruction. Language
   operations are explicit calls to frontend-selected compatibility bodies. */
static inline ZxValue zx_guarded(ZxRuntime *r, unsigned op, ZxValue fn,
                                 const ZxValue *args, size_t n) {
  if (op == ZX_GUARD_ITER_VALUE && n == 1) {
    zx_heap_safepoint(r);
    return zx_iterator_value(r, fn, args[0]);
  }
  return zx_call(r, fn, args, n);
}
#endif
