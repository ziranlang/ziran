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

/* Steps of a pure numeric loop and individual guarded operations share the
   same arithmetic, including the exact point at which integers widen. */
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
  case ZX_GUARD_INT:
    if (!isfinite(x)) {
      return 0;
    }
    *value = x > -1 && x < 1 ? 0 : trunc(x);
    return 1;
  case ZX_GUARD_FLOAT:
    *value = x;
    return 1;
  case ZX_GUARD_ABS:
    *value = fabs(x);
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
  if (x < 0) {
    x += h->length;
  }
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

int zx_collection_size(ZxValue, double *);
ZxValue *zx_plain_field(ZxValue, ZxValue);
int zx_default_prepend(ZxRuntime *, ZxValue);
ZxValue zx_wide_product(ZxRuntime *, int64_t, uint64_t);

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

/* A failed step must preserve both restart points. Filtered iterations
   pass zero and advance the restart point just like a successful add. */
static inline int zx_accumulator_step(ZxAccumulator *sum, ZxAccumulator *previous,
                                      double term) {
  if (!(fabs(term) <= 9007199254740991.0) || trunc(term) != term) {
    return 0;
  }
  *previous = *sum;
  zx_accumulate(sum, (int64_t)term);
  return 1;
}

int zx_accumulator_start(ZxValue, ZxAccumulator *);
ZxValue zx_accumulator_result(ZxRuntime *, ZxAccumulator);
int zx_wide_sum(ZxRuntime *, const ZxHeap *, ZxValue, ZxValue *);
int zx_wide_integer(ZxRuntime *, unsigned, ZxValue, ZxValue, ZxValue *);
int zx_list_binary(ZxRuntime *, unsigned, ZxValue, ZxValue, ZxValue *);
ZxValue *zx_map_slot(ZxValue, ZxValue);
int zx_map_read(ZxValue, ZxValue, ZxValue *);
int zx_trace_map_method(ZxRuntime *, ZxValue, ZxValue, int);
int zx_mapping_binding(ZxRuntime *, ZxValue, ZxValue, int);
unsigned zx_mapping_prefix(ZxValue, const ZxHeap *, size_t, unsigned);
void zx_mapping_finish(ZxValue);
ZxValue zx_text_chain(ZxRuntime *, ZxValue, const ZxValue *, size_t);
int zx_plain_string_call(ZxRuntime *, ZxValue, ZxValue, ZxValue *);
int zx_plain_string_arg(ZxRuntime *, ZxValue, ZxValue, ZxValue, ZxValue *);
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

int zx_numeric_binding(ZxRuntime *, unsigned, unsigned, unsigned, uint64_t);
int zx_call_binding(ZxRuntime *, ZxValue, ZxValue, unsigned, unsigned, unsigned);
int zx_bound_binding(ZxRuntime *, ZxValue, unsigned, unsigned, unsigned, uint64_t,
                     unsigned, unsigned, unsigned);

/* The wrapper has already made a private argument vector. When its elements
   match the fixed slots, the binder can give that vector directly to the
   function body. Objects in the final slot may have a keyword accessor. */
static inline int zx_exact_positional(const ZxValue *a) {
  if (a[0].type != ZX_ARRAY || a[0].heap->data || a[0].heap->array_prototype ||
      a[1].type != ZX_ARRAY || a[3].type != ZX_NUMBER || a[5].type != ZX_NUMBER ||
      a[5].number || a[6].type != ZX_NUMBER || a[6].number) {
    return 0;
  }
  const ZxHeap *v = a[0].heap;
  if (v->length != a[1].heap->length || v->length != a[3].number) {
    return 0;
  }
  for (size_t i = 0; i < v->length; ++i) {
    if (v->items[i].type == ZX_VOID) {
      return 0;
    }
  }
  if (!v->length) {
    return 1;
  }
  ZxValue last = v->items[v->length - 1];
  return last.type == ZX_NUMBER || last.type == ZX_BOOLEAN || last.type == ZX_STRING ||
         last.type == ZX_NULL ||
         (last.type == ZX_ARRAY && !last.heap->data && !last.heap->array_prototype);
}

/* A scalar call may elide a frame only when no debug hook, argument check,
   getter, collector or depth error could observe it. Captures used as binding
   metadata must still be valid cells, even though their values are unused. */
static inline int zx_numeric_closure(const ZxRuntime *r, ZxValue closure,
                                     uint64_t captures) {
  if (r->depth >= 512 || r->lua_debug_event || r->heap_count > r->next_collection ||
      (r->next_collection_bytes && r->allocation_bytes >= r->next_collection_bytes)) {
    return 0;
  }
  for (unsigned i = 0; captures; ++i, captures >>= 1) {
    if ((captures & 1) &&
        (i >= closure.heap->length || closure.heap->items[i].type != ZX_CELL)) {
      return 0;
    }
  }
  return 1;
}

static inline int zx_numeric_args(const ZxRuntime *r, ZxValue closure,
                                  const ZxValue *args, size_t n, unsigned arity,
                                  uint64_t captures) {
  if (n != arity || !zx_numeric_closure(r, closure, captures)) {
    return 0;
  }
  for (unsigned i = 0; i < arity; ++i) {
    if (args[i].type != ZX_NUMBER) {
      return 0;
    }
  }
  return 1;
}

/* Only a private rest wrapper owns its argument vector. Check the live
   capture on every call, including calls through a detached bound method. */
static inline int zx_bound_numbers(ZxRuntime *r, ZxValue closure, unsigned capture,
                                   unsigned method, const unsigned *keys,
                                   unsigned count, ZxValue **slots) {
  if (r->depth >= 504 || !zx_default_prepend(r, r->program.strings[method])) {
    return 0;
  }
  ZxValue self = closure.heap->items[capture].heap->items[0];
  for (unsigned i = 0; i < count; ++i) {
    ZxValue *slot = zx_plain_field(self, r->program.strings[keys[i]]);
    if (!slot || slot->type != ZX_NUMBER) {
      return 0;
    }
    /* Distinct string IDs can designate the same property. */
    for (unsigned j = 0; j < i; ++j) {
      if (slots[j] == slot) {
        return 0;
      }
    }
    slots[i] = slot;
  }
  return 1;
}

/* Count Unicode scalar positions without allocating an array of strings.
   A valid surrogate pair contributes one position. Lone units also count. */
size_t zx_codepoints(ZxHeap *);

static inline int zx_plain_length(ZxValue v, double *out) {
  if (v.type == ZX_STRING) {
    *out = (double)zx_codepoints(v.heap);
    return 1;
  }
  if (v.type == ZX_ARRAY && !v.heap->data && !v.heap->array_prototype) {
    *out = (double)v.heap->length;
    return 1;
  }
  return v.type == ZX_USERDATA && zx_collection_size(v, out);
}

static inline int string_space(uint16_t unit) {
  return (unit >= 9 && unit <= 13) || unit == 0x20 || unit == 0xa0 || unit == 0x1680 ||
         (unit >= 0x2000 && unit <= 0x200a) || unit == 0x2028 || unit == 0x2029 ||
         unit == 0x202f || unit == 0x205f || unit == 0x3000 || unit == 0xfeff;
}

static inline int python_space(uint16_t unit) {
  return (unit >= 0x1c && unit <= 0x1f) || unit == 0x85 ||
         (unit != 0xfeff && string_space(unit));
}

static inline int zx_ascii_case_units(const uint16_t *s, size_t length, unsigned first,
                                      uint16_t *mapped) {
  for (size_t i = 0; i < length; ++i) {
    if (s[i] >= 128) {
      return 0;
    }
    mapped[i] = s[i] - first < 26 ? s[i] ^ 32 : s[i];
  }
  return 1;
}

static inline int zx_get_name(ZxValue key) {
  static const uint16_t name[] = {'g', 'e', 't'};
  return key.type == ZX_STRING && key.heap->length == 3 &&
         !memcmp(key.heap->text, name, sizeof name);
}

static inline int zx_append_name(ZxValue key) {
  static const uint16_t name[] = {'a', 'p', 'p', 'e', 'n', 'd'};
  return key.type == ZX_STRING && key.heap->length == 6 &&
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

/* Consume a half-open integer progression without an iterator. All
   inputs are exact integers, so differences and the final increment fit
   int64_t even when crossing zero near the limits of binary64 precision. */
static inline int zx_range_integer(ZxValue v) {
  return v.type == ZX_NUMBER && fabs(v.number) <= 9007199254740991.0 &&
         trunc(v.number) == v.number;
}

static inline ZxValue zx_range_consume(ZxRuntime *r, unsigned op, ZxValue consumer,
                                       const ZxValue *args) {
  ZxValue begin = args[1], stop = args[2], step = args[3];
  if (stop.type == ZX_VOID) {
    stop = begin;
    begin = zx_number(0);
  }
  if (step.type == ZX_VOID) {
    step = zx_number(1);
  }
  if (zx_range_integer(begin) && zx_range_integer(stop) && zx_range_integer(step) &&
      step.number != 0 && r->depth < 504 && !r->lua_debug_event) {
    int64_t x = (int64_t)begin.number, end = (int64_t)stop.number;
    int64_t stride = (int64_t)step.number;
    int64_t distance = stride > 0 ? end - x : x - end;
    uint64_t count =
        distance <= 0 ? 0 : 1 + (distance - 1) / (stride > 0 ? stride : -stride);
    if (op == ZX_GUARD_RANGE_SUM) {
      /* No intermediate sum escapes. Divide the even factor first. With
         an odd count the endpoints have equal parity, even across zero. */
      if (!count) {
        return zx_number(0);
      }
      int64_t last = x + (int64_t)(count - 1) * stride;
      int64_t pair = x + last;
      if (count & 1) {
        pair /= 2;
      } else {
        count /= 2;
      }
      uint64_t magnitude = pair < 0 ? -pair : pair;
      if (magnitude <= UINT64_C(9007199254740991) / count) {
        return zx_number((double)(pair * (int64_t)count));
      }
      return zx_wide_product(r, pair, count);
    } else if (count <= UINT32_MAX && count <= SIZE_MAX / sizeof(ZxValue)) {
      zx_heap_safepoint(r);
      ZxValue result = zx_heap_value(r, ZX_ARRAY, (size_t)count);
      for (size_t i = 0; i < count; ++i, x += stride) {
        result.heap->items[i] = (ZxValue){ZX_NUMBER, .number = (double)x};
      }
      return result;
    }
  }
  ZxValue range = zx_call(r, args[0], args + 1, 3);
  ZxRoots roots = {r->roots, &range, 1};
  r->roots = &roots;
  ZxValue result = zx_call(r, consumer, &range, 1);
  r->roots = roots.parent;
  return result;
}

/* A dense, unmodified array cannot run user code during this scan. Reject a
   hole, custom element or non-finite comparison before any
   visible effect. Keep the original reduction order and comparison ties. */
static inline int zx_reduce_array(ZxRuntime *r, unsigned op, const ZxValue *args,
                                  ZxValue *result) {
  const ZxHeap *list = args[0].heap;
  if (list->data || list->array_prototype) {
    return 0;
  }
  size_t i = 0;
  double acc = 0;
  if (op == ZX_GUARD_SUM) {
    if (args[1].type != ZX_VOID) {
      if (args[1].type != ZX_NUMBER) {
        return 0;
      }
      acc = args[1].number;
    }
  } else {
    if (!list->length || list->items[0].type != ZX_NUMBER ||
        !isfinite(list->items[0].number)) {
      return 0;
    }
    acc = list->items[i++].number;
  }
  for (; i < list->length; ++i) {
    const ZxValue *item = list->items + i;
    if (item->type != ZX_NUMBER) {
      return 0;
    }
    double x = item->number;
    if (op == ZX_GUARD_SUM) {
      if (!zx_guard_number(ZX_GUARD_ADD, acc, x, &acc)) {
        return zx_wide_sum(r, list, args[1], result);
      }
    } else if (!isfinite(x)) {
      return 0;
    } else if (op == ZX_GUARD_MIN ? x <= acc : x >= acc) {
      acc = x;
    }
  }
  *result = zx_number(acc);
  return 1;
}

/* Only accept decimal digits whose complete magnitude fits in the exact
   integer range. Other syntaxes and conversions retain normal dispatch. */
static inline int zx_plain_int(ZxValue value, double *number) {
  if (value.type == ZX_NUMBER || value.type == ZX_BOOLEAN) {
    return zx_guard_number(ZX_GUARD_INT, value.number, 0, number);
  }
  if (value.type != ZX_STRING || !value.heap->length ||
      value.heap->builtin == ZX_HEAP_BYTES) {
    return 0;
  }
  const uint16_t *s = value.heap->text;
  size_t n = value.heap->length, first = s[0] == '+' || s[0] == '-';
  if (n == first || n - first > 16) {
    return 0;
  }
  uint64_t result = 0;
  for (size_t i = first; i < n; ++i) {
    unsigned digit = s[i] - '0';
    if (digit > 9) {
      return 0;
    }
    result = result * 10 + digit;
  }
  if (result > UINT64_C(9007199254740991)) {
    return 0;
  }
  *number = s[0] == '-' && result ? -(double)result : (double)result;
  return 1;
}

/* Both execution engines use the same guard. The function and operands are
   already evaluated in source order. A miss runs the full language operation
   on those exact values, without repeating a read or a user callback. */
static inline ZxValue zx_guarded(ZxRuntime *r, unsigned op, ZxValue fn,
                                 const ZxValue *args, size_t n) {
  if (op == ZX_GUARD_ADD && n == 3 && args[1].type == ZX_STRING &&
      args[2].type == ZX_STRING && args[1].heap->builtin != ZX_HEAP_BYTES &&
      args[2].heap->builtin != ZX_HEAP_BYTES && r->depth < 504 && !r->lua_debug_event) {
    zx_heap_safepoint(r);
    return zx_binary(r, 0, args[1], args[2]);
  }
  if (n == 3 && (op == ZX_GUARD_MUL || op == ZX_GUARD_ADD) &&
      (args[1].type == ZX_ARRAY || args[2].type == ZX_ARRAY) && r->depth < 504 &&
      !r->lua_debug_event) {
    zx_heap_safepoint(r);
    ZxValue list;
    if (zx_list_binary(r, op, args[1], args[2], &list)) {
      return list;
    }
  }
  if ((op == ZX_GUARD_RANGE_LIST || op == ZX_GUARD_RANGE_SUM) && n == 4) {
    return zx_range_consume(r, op, fn, args);
  }
  if (op >= ZX_GUARD_SUM && op <= ZX_GUARD_MAX && n == (op == ZX_GUARD_SUM ? 2 : 1) &&
      args[0].type == ZX_ARRAY && r->depth < 504 && !r->lua_debug_event) {
    ZxValue value;
    if (zx_reduce_array(r, op, args, &value)) {
      return value;
    }
  }
  if (op == ZX_GUARD_TEXT && n == 1 && r->depth < 504 && !r->lua_debug_event) {
    ZxValue v = args[0];
    if (v.type == ZX_STRING && v.heap->builtin != ZX_HEAP_BYTES) {
      return v;
    }
    if (v.type == ZX_NUMBER && fabs(v.number) <= 9007199254740991.0 &&
        trunc(v.number) == v.number && (v.number != 0 || !signbit(v.number))) {
      zx_heap_safepoint(r);
      return zx_text(r, v);
    }
    if (v.type == ZX_BOOLEAN || v.type == ZX_NULL) {
      zx_heap_safepoint(r);
      return zx_utf8(r, v.type == ZX_NULL ? "None" : v.number ? "True" : "False");
    }
  }
  if (zx_guard_unary(op) && n == 1 && r->depth < 504 && !r->lua_debug_event) {
    ZxValue v = args[0];
    double result;
    if (op == ZX_GUARD_INT ? zx_plain_int(v, &result)
                           : (v.type == ZX_NUMBER || v.type == ZX_BOOLEAN) &&
                                 zx_guard_number(op, v.number, 0, &result)) {
      return zx_number(result);
    }
  }
  if (op == ZX_GUARD_LENGTH && n == 1 && r->depth < 504 && !r->lua_debug_event) {
    double size;
    if (zx_plain_length(args[0], &size)) {
      return (ZxValue){ZX_NUMBER, .number = size};
    }
  }
  if (((op == ZX_GUARD_MAP_GET && n == 3) ||
       (op == ZX_GUARD_MAP_GET_DEFAULT && n == 4)) &&
      zx_get_name(args[1]) && zx_collection_kind(args[0]) == ZX_BUILTIN_MAP &&
      args[0].heap->items[2].type == ZX_VOID && r->depth < 504 && !r->lua_debug_event) {
    ZxValue *slot = zx_map_slot(args[0], args[2]);
    return slot ? *slot : n == 4 ? args[3] : zx_null();
  }
  if (op == ZX_GUARD_TEXT_CHAIN && n >= 4 && n <= 2 + ZX_TEXT_CHAIN_LIMIT) {
    zx_heap_safepoint(r);
    return zx_text_chain(r, fn, args, n);
  }
  if (op == ZX_GUARD_MEMBER && n >= 3) {
    zx_heap_safepoint(r);
    if (args[0].type == ZX_STRING && r->depth < 504 && !r->lua_debug_event) {
      ZxValue result;
      if ((n == 3 && zx_plain_string_call(r, args[0], args[1], &result)) ||
          (n == 4 && zx_plain_string_arg(r, args[0], args[1], args[2], &result))) {
        return result;
      }
    }
    if (args[0].type == ZX_OBJECT && r->depth < 504 && !r->lua_debug_event) {
      ZxValue *tag = zx_plain_field(args[0], args[n - 1]);
      if (tag && tag->type == ZX_FUNCTION) {
        ZxValue *method = zx_plain_field(args[0], args[1]);
        if (method && method->type == ZX_FUNCTION) {
          /* The call can replace its own field and collect the old target. */
          ZxValue target = *method;
          ZxRoots roots = {r->roots, &target, 1};
          r->roots = &roots;
          ZxValue result = zx_call_receiver(r, target, args[0], args + 2, n - 3);
          r->roots = roots.parent;
          return result;
        }
      }
    }
    return zx_call(r, fn, args, n - 1);
  }
  if (op == ZX_GUARD_ITER_VALUE && n == 1) {
    zx_heap_safepoint(r);
    return zx_iterator_value(r, fn, args[0]);
  }
  if (op == ZX_GUARD_TRUTH && n == 1 &&
      (args[0].type == ZX_BOOLEAN || args[0].type == ZX_NUMBER)) {
    double x = args[0].number;
    return (ZxValue){ZX_BOOLEAN, .number = x != 0 && !isnan(x)};
  }
  if (op == ZX_GUARD_INDEX && n == 2 && args[0].type == ZX_ARRAY &&
      args[1].type == ZX_NUMBER) {
    const ZxValue *v = zx_guard_element(args[0].heap, args[1].number);
    if (v) {
      return *v;
    }
  }
  if (op == ZX_GUARD_POSITIONAL && n == 7 && zx_exact_positional(args)) {
    return args[0];
  }
  if (op == ZX_GUARD_INDEX && n == 2 && args[0].type == ZX_USERDATA) {
    ZxValue item;
    if (zx_map_read(args[0], args[1], &item)) {
      return item;
    }
  }
  if (op == ZX_GUARD_STORE && n == 3) {
    if (args[0].type == ZX_ARRAY && args[1].type == ZX_NUMBER) {
      ZxValue *slot = zx_guard_element(args[0].heap, args[1].number);
      if (slot) {
        *slot = args[2];
        return zx_void();
      }
    } else if (zx_collection_kind(args[0]) == ZX_BUILTIN_MAP) {
      zx_collection_insert(args[0], args[1], args[2]);
      return zx_void();
    }
  }
  if (op == ZX_GUARD_APPEND && n == 3 && args[0].type == ZX_ARRAY &&
      zx_append_name(args[1])) {
    ZxHeap *list = args[0].heap;
    if (!list->data && !list->array_prototype && list->length < UINT32_MAX) {
      ZxValue value = args[2];
      zx_reserve_values(r, list, list->length + 1);
      list->items[list->length++] = value;
      return zx_null();
    }
  }
  double value;
  if (n == 3 && (op <= ZX_GUARD_GE || zx_guard_bits(op)) && args[1].type == ZX_NUMBER &&
      args[2].type == ZX_NUMBER &&
      zx_guard_number(op, args[1].number, args[2].number, &value)) {
    return (ZxValue){zx_guard_comparison(op) ? ZX_BOOLEAN : ZX_NUMBER, .number = value};
  }
  zx_heap_safepoint(r);
  if (n == 3 && (op <= ZX_GUARD_MUL || zx_guard_bits(op)) && r->depth < 504 &&
      !r->lua_debug_event) {
    ZxValue result;
    if (zx_wide_integer(r, op, args[1], args[2], &result)) {
      return result;
    }
  }
  return zx_call(r, fn, args, n);
}
#endif
