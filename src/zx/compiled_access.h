/* Reads and writes of elements and fields for machine code that calls a function for
 * each, as `ziran build --gpu` writes it. Clang gets the same steps as LLVM IR, see
 * elements.h and field_slots.h in the compiler. A is the operands of the instruction.
 */
#include "numeric_views.h"

/* Records with more fields than this take the general way when a key moves. */
enum { FIELD_SEARCH = 16 };

/* The bytes of element KEY of a numeric array whose bytes stay where they are, and
 * their KIND, or NULL. */
static inline unsigned char *fixed_element(const ZxValue *base, const ZxValue *key,
                                           int *kind) {
  static const unsigned char widths[] = {1, 1, 1, 2, 2, 4, 4, 4, 8};
  if (base->type != ZX_USERDATA || key->type != ZX_NUMBER ||
      !(key->number >= 0 && key->number < base->heap->fixed_words)) {
    return NULL;
  }
  const ZxViewSpan *span = base->heap->data;
  uint32_t index = (uint32_t)key->number;
  if (index != key->number || *span->detached || span->kind < ZX_TA_I8 ||
      span->kind > ZX_TA_F64) {
    return NULL;
  }
  *kind = span->kind;
  return span->data + (size_t)index * widths[span->kind - ZX_TA_I8];
}

#define ELEMENT(type)                                                                  \
  {                                                                                    \
    type element;                                                                      \
    memcpy(&element, bytes, sizeof element);                                           \
    *number = element;                                                                 \
    return 1;                                                                          \
  }

static inline int read_element(const unsigned char *bytes, int kind, double *number) {
  switch (kind) {
  case ZX_TA_I8:
    ELEMENT(int8_t)
  case ZX_TA_U8:
  case ZX_TA_CLAMPED:
    ELEMENT(uint8_t)
  case ZX_TA_I16:
    ELEMENT(int16_t)
  case ZX_TA_U16:
    ELEMENT(uint16_t)
  case ZX_TA_I32:
    ELEMENT(int32_t)
  case ZX_TA_U32:
    ELEMENT(uint32_t)
  case ZX_TA_F32:
    ELEMENT(float)
  case ZX_TA_F64:
    ELEMENT(double)
  default:
    return 0;
  }
}

#undef ELEMENT

/* The runtime takes a clamped byte and a number that no int64_t holds. */
static inline int write_element(unsigned char *bytes, int kind, double number) {
  if (kind == ZX_TA_F64) {
    memcpy(bytes, &number, sizeof number);
    return 1;
  }
  if (kind == ZX_TA_F32) {
    float element = (float)number;
    memcpy(bytes, &element, sizeof element);
    return 1;
  }
  if (kind == ZX_TA_CLAMPED || !(number >= -0x1p63 && number < 0x1p63)) {
    return 0;
  }
  uint32_t word = (uint32_t)(int64_t)number;
  uint16_t half = (uint16_t)word;
  if (kind == ZX_TA_I32 || kind == ZX_TA_U32) {
    memcpy(bytes, &word, sizeof word);
  } else if (kind == ZX_TA_I16 || kind == ZX_TA_U16) {
    memcpy(bytes, &half, sizeof half);
  } else {
    *bytes = (unsigned char)word;
  }
  return 1;
}

void zx_ir_get_item(Invocation *ctx, const uint32_t *a, uint32_t count) {
  ZxValue *registers = ctx->native.frame.registers;
  const ZxValue *base = registers + a[1], *key = registers + a[2];
  const ZxValue *slot = zx_plain_slot(*base, *key);
  int kind;
  double number;
  const unsigned char *bytes;
  if (slot) {
    registers[a[0]] = zx_read_value(slot);
  } else if ((bytes = fixed_element(base, key, &kind)) &&
             read_element(bytes, kind, &number)) {
    registers[a[0]] = (ZxValue){ZX_NUMBER, .number = number};
  } else {
    zx_op_GET(ctx, a, count);
  }
}

void zx_ir_set_item(Invocation *ctx, const uint32_t *a, uint32_t count) {
  ZxValue *registers = ctx->native.frame.registers;
  const ZxValue *base = registers + a[0], *key = registers + a[1];
  const ZxValue *value = registers + a[2];
  ZxValue *slot = zx_plain_slot(*base, *key);
  int kind;
  unsigned char *bytes;
  if (slot) {
    *slot = zx_read_value(value);
  } else if (value->type != ZX_NUMBER || !(bytes = fixed_element(base, key, &kind)) ||
             !write_element(bytes, kind, value->number)) {
    zx_op_SET(ctx, a, count);
  }
}

/* The own field KEY of a record without a side index, or NULL. It is mostly at PLACE,
 * where it was the last time. The key must be the very string in the record. */
static inline ZxValue *field_place(const ZxValue *base, const ZxValue *key,
                                   uint32_t *place) {
  if (base->type != ZX_OBJECT || key->type != ZX_STRING || base->heap->data) {
    return NULL;
  }
  const ZxHeap *record = base->heap, *name = key->heap;
  uint32_t at = __atomic_load_n(place, __ATOMIC_RELAXED);
  if (at < record->length && record->keys[at].heap == name) {
    return record->items + at;
  }
  for (at = 0; record->length <= FIELD_SEARCH && at < record->length; at++) {
    if (record->keys[at].heap == name) {
      __atomic_store_n(place, at, __ATOMIC_RELAXED);
      return record->items + at;
    }
  }
  return NULL;
}

/* One more operand says which of PLACES belongs to the instruction. */
void zx_ir_get_field(Invocation *ctx, const uint32_t *a, uint32_t *places) {
  ZxValue *registers = ctx->native.frame.registers;
  const ZxValue *field = field_place(registers + a[1], registers + a[2], places + a[3]);
  if (field) {
    registers[a[0]] = zx_read_value(field);
  } else {
    zx_op_GET(ctx, a, 3);
  }
}

void zx_ir_set_field(Invocation *ctx, const uint32_t *a, uint32_t *places) {
  ZxValue *registers = ctx->native.frame.registers;
  ZxValue *field = field_place(registers + a[0], registers + a[1], places + a[3]);
  if (field && registers[a[0]].heap->builtin < ZX_NUMBER_KINDS) {
    *field = zx_read_value(registers + a[2]);
  } else {
    zx_op_SET(ctx, a, 3);
  }
}

/* Reads `length`. An array with a side record can be longer than its dense part. */
void zx_ir_get_length(Invocation *ctx, const uint32_t *a, uint32_t count) {
  ZxValue *registers = ctx->native.frame.registers;
  const ZxValue *base = registers + a[1];
  if (base->type == ZX_STRING ||
      (base->type == ZX_ARRAY && !base->heap->builtin && !base->heap->data)) {
    registers[a[0]] = (ZxValue){ZX_NUMBER, .number = (double)base->heap->length};
  } else {
    zx_op_GET(ctx, a, count);
  }
}

/* Keep the allocation path out of repeated calls so their arguments stay in
   registers. The runtime checks the function number and capture count here. */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static void
first_direct_call(Invocation *ctx, ZxValue *result, uint32_t id,
                  const ZxValue *arguments, uint32_t count) {
  ZxValue closure = zx_direct_closure(ctx->runtime, id);
  zx_ir_call(ctx, result, &closure, arguments, count);
}

/* The fixed direct-function array roots its slots across the dispatcher poll. */
void zx_ir_call_id(Invocation *ctx, ZxValue *result, uint32_t id,
                   const ZxValue *arguments, uint32_t count) {
  ZxHeap *cache = ctx->runtime->direct_functions.heap;
  if (cache && id < cache->length && cache->items[id].heap) {
    zx_ir_call(ctx, result, &cache->items[id], arguments, count);
  } else {
    first_direct_call(ctx, result, id, arguments, count);
  }
}
