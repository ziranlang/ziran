#ifndef ZIRAN_ZX_TRACE_LUA_H
#define ZIRAN_ZX_TRACE_LUA_H
#include "heap.h"
#include "lua_ops.h"
#include <math.h>

/* Invariant lookups are checked at entry. A lookup only traverses raw tables
   without metatables. Neither a proxy nor a replacement function can run here. */
enum { ZX_TRACE_CAP = 0, ZX_TRACE_TEXT = 255, ZX_TRACE_BINDINGS = 24 };

enum { ZX_TRACE_BYTE = 40, ZX_TRACE_XOR, ZX_TRACE_FLOOR };

typedef struct {
  unsigned source, key, intrinsic;
} ZxTraceBinding;

static inline int zx_trace_bindings(ZxRuntime *r, ZxFrame *frame,
                                    const ZxTraceBinding *path, unsigned count) {
  ZxValue values[ZX_TRACE_BINDINGS + 1];
  if (count > ZX_TRACE_BINDINGS) {
    return 0;
  }
  for (unsigned i = 1; i <= count; ++i) {
    const ZxTraceBinding *b = path + i - 1;
    if (b->source == ZX_TRACE_CAP) {
      ZxHeap *closure = frame->closure.heap;
      if (b->key >= closure->length || closure->items[b->key].type != ZX_CELL) {
        return 0;
      }
      values[i] = closure->items[b->key].heap->items[0];
    } else if (b->source == ZX_TRACE_TEXT) {
      values[i] = r->program.strings[b->key];
    } else {
      ZxValue obj = values[b->source], key = values[b->key];
      if (obj.type != ZX_TABLE || key.type != ZX_STRING ||
          key.heap->builtin != ZX_HEAP_BYTES ||
          zx_table_metatable(obj).type == ZX_TABLE) {
        return 0;
      }
      values[i] = zx_table_get(obj, key);
    }
    if (b->intrinsic) {
      ZxValue fn = values[i];
      if (fn.type != ZX_FUNCTION || fn.heap->builtin != ZX_HEAP_NATIVE ||
          fn.heap->length || fn.heap->function >= r->native_count) {
        return 0;
      }
      ZxNative native = r->natives[fn.heap->function].function;
      if (!native || native != (b->intrinsic == ZX_TRACE_BYTE  ? r->lua_byte
                                : b->intrinsic == ZX_TRACE_XOR ? r->lua_bxor
                                                               : r->lua_floor)) {
        return 0;
      }
    }
  }
  return 1;
}

static inline int zx_trace_byte(const ZxHeap *bytes, double index, double *out) {
  if (bytes->builtin != ZX_HEAP_BYTES || !(index >= 1 && index <= bytes->length)) {
    return 0;
  }
  *out = bytes->text[(size_t)index - 1];
  return 1;
}

static inline int zx_trace_xor(double x, double y, double *out) {
  if (!(x >= 0 && x < 4294967296.0 && y >= 0 && y < 4294967296.0)) {
    return 0;
  }
  *out = (double)(int32_t)((uint32_t)x ^ (uint32_t)y);
  return 1;
}
#endif
