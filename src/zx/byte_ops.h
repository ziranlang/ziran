#ifndef ZIRAN_ZX_BYTE_OPS_H
#define ZIRAN_ZX_BYTE_OPS_H

#include "lua_fast.h"

/* These tags exist only in private temporaries. They cannot be passed to a
   callback, put in a heap object or placed in the VM's root set. */
enum { ZX_LOCAL_BYTES = -10, ZX_LOCAL_BYTE = -11 };

typedef struct {
  uint64_t used;
  char bytes[64];
  ZxValue sample;
} ZxByteBuffer;

static inline int zx_builder_builtin(ZxRuntime *r, ZxValue fn, ZxNative expected) {
  return expected && fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_HEAP_NATIVE &&
         !fn.heap->length && fn.heap->function < r->native_count &&
         r->natives[fn.heap->function].function == expected;
}

static inline int zx_builder_get(ZxValue *out, ZxValue obj, ZxValue key) {
  if (obj.type != ZX_TABLE || key.type != ZX_STRING ||
      key.heap->builtin != ZX_HEAP_BYTES) {
    return 0;
  }
  *out = zx_lua_byte_field(obj, key);
  return out->type != ZX_VOID;
}

/* Guard the live native function as well as its operands. No conversion,
 * callback or allocation is allowed while a reader can still decline. */
static inline int zx_reader_byte(ZxRuntime *r, ZxValue *out, ZxValue fn, ZxValue text,
                                 ZxValue index) {
  if (!zx_builder_builtin(r, fn, r->lua_byte) || text.type != ZX_STRING ||
      text.heap->builtin != ZX_HEAP_BYTES || index.type != ZX_NUMBER ||
      !(index.number >= 1 && index.number <= text.heap->length)) {
    return 0;
  }
  *out = (ZxValue){ZX_NUMBER, .number = text.heap->text[(size_t)index.number - 1]};
  return 1;
}

/* The enclosing reader already checked hooks and pending collection.
   Account for its omitted frame and never run an unknown callee here.
   A miss restarts the reader before any observable action. */
static inline int zx_reader_scalar(ZxRuntime *r, ZxValue *out, ZxValue fn,
                                   ZxValue input) {
  if (r->depth >= 511 || fn.type != ZX_FUNCTION ||
      fn.heap->builtin != ZX_HEAP_CLOSURE ||
      r->program.functions[fn.heap->function].result != ZX_RESULT_PACK ||
      input.type != ZX_NUMBER || !(input.number >= 0 && input.number < 256) ||
      signbit(input.number) || input.number != (unsigned)input.number) {
    return 0;
  }
  ZxScalarCache *cache = ((ZxClosureHeap *)fn.heap)->scalar_cache;
  return cache && zx_scalar_valid(r, fn.heap, cache) &&
         zx_scalar_lookup(&cache->results, (unsigned)input.number, out);
}

/* Only used immediately before a return. The slice may allocate. */
static inline int zx_reader_slice(ZxRuntime *r, ZxValue *out, ZxValue fn, ZxValue text,
                                  ZxValue first, ZxValue last) {
  if (!zx_builder_builtin(r, fn, r->lua_sub) || text.type != ZX_STRING ||
      text.heap->builtin != ZX_HEAP_BYTES || first.type != ZX_NUMBER ||
      last.type != ZX_NUMBER ||
      !(first.number >= 1 && first.number <= last.number &&
        last.number <= text.heap->length)) {
    return 0;
  }
  size_t start = (size_t)first.number - 1;
  *out = zx_lua_slice(r, text, start, (size_t)last.number - start);
  return 1;
}

static inline int zx_builder_slice(ZxRuntime *r, ZxByteBuffer *buffer, ZxValue *out,
                                   ZxValue fn, ZxValue text, ZxValue start,
                                   ZxValue end) {
  if (!zx_builder_builtin(r, fn, r->lua_sub) || text.type != ZX_STRING ||
      text.heap->builtin != ZX_HEAP_BYTES || start.type != ZX_NUMBER ||
      end.type != ZX_NUMBER || start.number != end.number ||
      !(start.number >= 1 && start.number <= text.heap->length)) {
    return 0;
  }
  uint16_t byte = text.heap->text[(size_t)start.number - 1];
  if (byte > 255) {
    return 0;
  }
  buffer->sample = text;
  *out = (ZxValue){ZX_LOCAL_BYTE, .number = byte};
  return 1;
}

static inline int zx_builder_store(ZxByteBuffer *buffer, ZxValue table, ZxValue index,
                                   ZxValue item) {
  if (table.type != ZX_LOCAL_BYTES || index.type != ZX_NUMBER ||
      item.type != ZX_LOCAL_BYTE ||
      !(index.number >= 1 && index.number <= sizeof buffer->bytes &&
        index.number == (unsigned)index.number)) {
    return 0;
  }
  unsigned offset = (unsigned)index.number - 1;
  buffer->bytes[offset] = (char)(unsigned char)item.number;
  buffer->used |= UINT64_C(1) << offset;
  return 1;
}

/* The written positions must be exactly 1..n. A sparse table or a custom
   string conversion requires the original table and ordinary Lua calls. */
static inline ZxValue zx_builder_finish(ZxRuntime *r, ZxByteBuffer *buffer, ZxValue fn,
                                        ZxValue table) {
  uint64_t used = buffer->used;
  if (!zx_builder_builtin(r, fn, r->lua_table_concat) || table.type != ZX_LOCAL_BYTES ||
      !used || (used & (used + 1)) ||
      zx_lua_metamethod(r, buffer->sample, "__tostring").type != ZX_VOID) {
    return (ZxValue){0};
  }
  size_t n = 0;
  for (; used; used >>= 1) {
    ++n;
  }
  return zx_lua_string(r, buffer->bytes, n);
}
#endif
