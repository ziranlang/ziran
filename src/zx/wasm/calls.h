#ifndef ZIRAN_ZX_WASM_CALLS_H
#define ZIRAN_ZX_WASM_CALLS_H
/* The engine functions of engine.h. Part of compiled.c, whose invocations and
   operations translated functions share with those that LLVM compiles. */
#include "engine.h"
#include "zx/numeric_views.h"
#include <math.h>

const uint32_t zx_wasm_line_offset = offsetof(Invocation, native) +
                                     offsetof(ZxNativeContext, frame) +
                                     offsetof(ZxFrame, line);
const uint32_t zx_wasm_closure_offset = offsetof(Invocation, native) +
                                        offsetof(ZxNativeContext, frame) +
                                        offsetof(ZxFrame, closure);
#ifdef ZX_RESUMABLE
const uint32_t zx_wasm_at_offset = offsetof(Invocation, native) +
                                   offsetof(ZxNativeContext, frame) +
                                   offsetof(ZxFrame, at);
#endif

/* A table, as a call that is being built again may not call functions that can fail. */
static const void *const operations[256] = {
#define ZX_COMPILED_OPS
#define ZX_INSTRUCTION(name, id, count, ...) [id] = (const void *)zx_op_##name,
#include "zx/instructions.def"
#undef ZX_INSTRUCTION
#undef ZX_COMPILED_OPS
};

static uint32_t operation_slot(uint32_t op) {
  /* These two enter translated functions directly. */
  return (uint32_t)(uintptr_t)(op == ZX_OP_CALL     ? (const void *)zx_wasm_call
                               : op == ZX_OP_METHOD ? (const void *)zx_wasm_method
                                                    : operations[op]);
}

uint32_t zx_wasm_operation(uint32_t op) {
  if (op >= sizeof operations / sizeof *operations || !operations[op]) {
    zx_error("no compiled form of instruction %u", op);
  }
  return operation_slot(op);
}

int zx_wasm_truth(void *ctx, uint32_t slot) {
  return zx_ir_truth(ctx, slot);
}

void zx_wasm_unbox(void *context, uint32_t pc) {
  Invocation *ctx = context;
  ZxFrame *frame = &ctx->native.frame;
  const ZxFunction *f = &ctx->runtime->program.functions[frame->closure.heap->function];
  const uint32_t *a = f->code[pc].args;
  zx_report_unbox(ctx->runtime, frame, f->code, pc, a[1], a[2],
                  *zx_frame_register(frame, a[2]));
}

/* A function of plain numbers has no frame, so an error in it gets one here. */
void zx_wasm_memory_check(ZxMemory *m, uint32_t address, uint32_t width, uint32_t line,
                          uint32_t id) {
  ZxRuntime *r = (ZxRuntime *)(void *)((char *)m - offsetof(ZxRuntime, memory));
  ZxFrame frame = {.parent = r->frame}, *before = r->frame;
  if (!(before && before->closure.type == ZX_FUNCTION &&
        before->closure.heap->builtin == ZX_HEAP_CLOSURE &&
        before->closure.heap->function == id)) {
    frame.closure = zx_direct_closure(r, id);
    frame.line = line;
    r->frame = &frame;
  }
  zx_memory_check(m, address, width);
  r->frame = before;
}

uint32_t zx_wasm_word(double value) {
  return zx_to_uint32(value);
}

double zx_wasm_remainder(double x, double y) {
  return zx_number_remainder(x, y);
}

double zx_wasm_power(double x, double y) {
  return zx_binary_plain(NULL, 5, (ZxValue){ZX_NUMBER, .number = x},
                         (ZxValue){ZX_NUMBER, .number = y})
      .number;
}

double zx_wasm_fmod(double x, double y) {
  return fmod(x, y);
}

float zx_wasm_fmodf(float x, float y) {
  return fmodf(x, y);
}

ZxValue *zx_wasm_field(const ZxValue *object, const ZxValue *key, uint32_t *place) {
  /* A longer search costs more than the general way with its index. */
  enum { SEARCH = 16 };

  if (object->type != ZX_OBJECT || object->heap->data ||
      object->heap->length > SEARCH) {
    return NULL;
  }
  ZxValue *slot = zx_read_field(*object, *key);
  if (slot) {
    size_t index = (size_t)(slot - object->heap->items);
    /* Another copy of the same text is as good a key, and this one is found
       by its address the next time. Names that records share stay as they are. */
    if (object->heap->keys == object->heap->items + object->heap->capacity) {
      object->heap->keys[index].heap = key->heap;
    }
    *place = (uint32_t)index;
  }
  return slot;
}

ZxValue *zx_wasm_stored_field(const ZxValue *object, const ZxValue *key,
                              uint32_t *place) {
  return object->type == ZX_OBJECT && object->heap->builtin >= ZX_NUMBER_KINDS
             ? NULL
             : zx_wasm_field(object, key, place);
}

/* The bytes of element KEY of a typed array of numbers that never move. */
static inline void *view_element(const ZxValue *object, double key, int *kind) {
  static const unsigned char sizes[ZX_TA_F16] = {
      [ZX_TA_I8] = 1,  [ZX_TA_U8] = 1,  [ZX_TA_CLAMPED] = 1,
      [ZX_TA_I16] = 2, [ZX_TA_U16] = 2, [ZX_TA_I32] = 4,
      [ZX_TA_U32] = 4, [ZX_TA_F32] = 4, [ZX_TA_F64] = 8};
  if (object->type != ZX_USERDATA || !(key >= 0 && key < object->heap->fixed_words) ||
      (uint32_t)key != key) {
    return NULL;
  }
  const ZxViewSpan *span = object->heap->data;
  *kind = span->kind;
  return *span->detached ? NULL : span->data + (size_t)(uint32_t)key * sizes[*kind];
}

static int view_get(const ZxValue *object, double key, double *out) {
  int kind = 0;
  const void *at = view_element(object, key, &kind);
  if (!at) {
    return 0;
  }
  switch (kind) {
  case ZX_TA_U8:
  case ZX_TA_CLAMPED:
    *out = *(const uint8_t *)at;
    return 1;
  case ZX_TA_I8:
    *out = *(const int8_t *)at;
    return 1;
  case ZX_TA_U16:
    *out = *(const uint16_t *)at;
    return 1;
  case ZX_TA_I16:
    *out = *(const int16_t *)at;
    return 1;
  case ZX_TA_U32:
    *out = *(const uint32_t *)at;
    return 1;
  case ZX_TA_I32:
    *out = *(const int32_t *)at;
    return 1;
  case ZX_TA_F32:
    *out = *(const float *)at;
    return 1;
  case ZX_TA_F64:
    *out = *(const double *)at;
    return 1;
  default:
    return 0;
  }
}

static int view_set(const ZxValue *object, double key, double value) {
  int kind = 0;
  void *at = view_element(object, key, &kind);
  if (!at) {
    return 0;
  }
  switch (kind) {
  case ZX_TA_U8:
  case ZX_TA_I8:
    *(uint8_t *)at = (uint8_t)zx_to_uint32(value);
    return 1;
  case ZX_TA_U16:
  case ZX_TA_I16:
    *(uint16_t *)at = (uint16_t)zx_to_uint32(value);
    return 1;
  case ZX_TA_U32:
  case ZX_TA_I32:
    *(uint32_t *)at = zx_to_uint32(value);
    return 1;
  case ZX_TA_F32:
    *(float *)at = (float)value;
    return 1;
  case ZX_TA_F64:
    *(double *)at = value;
    return 1;
  default:
    return 0;
  }
}

int zx_wasm_view_length(const ZxRuntime *r, const ZxValue *view, ZxValue *to) {
  if (view->type != ZX_USERDATA || !zx_view_length_fixed(r, view->heap)) {
    return 0;
  }
  to->type = ZX_NUMBER;
  to->number = view->heap->fixed_words;
  return 1;
}

int zx_wasm_element_get(const ZxValue *object, double key, ZxValue *to) {
  if (object->type == ZX_ARRAY) {
    ZxValue *slot = zx_plain_slot(*object, (ZxValue){ZX_NUMBER, .number = key});
    if (!slot) {
      return 0;
    }
    to->type = slot->type;
    to->word = slot->word;
    return 1;
  }
  double value;
  if (view_get(object, key, &value)) {
    to->type = ZX_NUMBER;
    to->number = value;
    return 1;
  }
  return 0;
}

int zx_wasm_element_set(const ZxValue *object, double key, const ZxValue *from) {
  if (object->type == ZX_ARRAY) {
    ZxValue *slot = zx_plain_slot(*object, (ZxValue){ZX_NUMBER, .number = key});
    if (!slot) {
      return 0;
    }
    slot->type = from->type;
    slot->word = from->word;
    return 1;
  }
  return from->type == ZX_NUMBER && view_set(object, key, from->number);
}

#endif
