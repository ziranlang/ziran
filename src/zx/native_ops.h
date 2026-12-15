#ifndef ZIRAN_ZX_NATIVE_OPS_H
#define ZIRAN_ZX_NATIVE_OPS_H

#include "heap.h"
#include "guarded.h"
#include "trace_lua.h"
#include "lua_fast.h"
#include "byte_ops.h"
#include <string.h>

/* A value is larger than an ARM argument register. Share the copies, bounds
   checks and heap checks across generated call sites in size builds. Keep
   the normal inlining policy for speed builds and standalone C compilers. */
#if defined(__OPTIMIZE_SIZE__) && defined(__GNUC__) && !defined(__TINYC__)
#define ZX_NATIVE_OP static __attribute__((noinline, unused))
#else
#define ZX_NATIVE_OP static inline
#endif

ZX_NATIVE_OP void zx_load_local(ZxFrame *frame, ZxValue *result, uint32_t local) {
  *result = *zx_frame_local(frame, local);
}

ZX_NATIVE_OP void zx_store_local(ZxFrame *frame, uint32_t local, const ZxValue *value) {
  *zx_frame_local(frame, local) = *value;
}

ZX_NATIVE_OP void zx_init_local(ZxFrame *frame, uint32_t local, const ZxValue *value) {
  *zx_frame_local_slot(frame, local) = *value;
}

ZX_NATIVE_OP void zx_load_global(ZxRuntime *r, ZxValue *result, uint32_t module,
                                 uint32_t slot) {
  *result = *zx_global(r, module, slot);
}

ZX_NATIVE_OP void zx_store_global(ZxRuntime *r, uint32_t module, uint32_t slot,
                                  const ZxValue *value) {
  *zx_global(r, module, slot) = *value;
}

ZX_NATIVE_OP void zx_load_capture(ZxFrame *frame, ZxValue *result, uint32_t slot) {
  ZxHeap *closure = frame->closure.heap;
  if (slot >= closure->length || closure->items[slot].type != ZX_CELL) {
    zx_error("bad capture");
  }
  *result = closure->items[slot].heap->items[0];
}

ZX_NATIVE_OP void zx_load_builtin(ZxRuntime *r, ZxValue *result, unsigned id) {
  zx_heap_safepoint(r);
  *result = zx_builtin(r, id);
}

ZX_NATIVE_OP void zx_load_closure(ZxRuntime *r, ZxValue *result, uint32_t id) {
  zx_heap_safepoint(r);
  *result = zx_closure(r, id, NULL, 0);
}

ZX_NATIVE_OP void zx_load_local_cell(ZxRuntime *r, ZxFrame *frame, ZxValue *result,
                                     uint32_t local) {
  zx_heap_safepoint(r);
  *result = zx_local_cell(r, frame, local);
}

/* Only frame slots and C temporaries are passed by address. A collection
   keeps these locations stable. Read their contents after the safepoint,
   and take the normal by-value snapshot before any getter or setter runs. */
ZX_NATIVE_OP void zx_load_property(ZxRuntime *r, ZxValue *result, const ZxValue *object,
                                   const ZxValue *key) {
  zx_heap_safepoint(r);
  *result = zx_get(r, *object, *key);
}

ZX_NATIVE_OP void zx_store_property(ZxRuntime *r, const ZxValue *object,
                                    const ZxValue *key, const ZxValue *value) {
  zx_heap_safepoint(r);
  zx_set(r, *object, *key, *value);
}

ZX_NATIVE_OP void zx_invoke_into(ZxRuntime *r, ZxValue *result, const ZxValue *callee,
                                 const ZxValue *args, size_t count) {
  *result = zx_call(r, *callee, args, count);
}

/* Small calls share their argument snapshots as well as the collection check.
   Load after collection, then keep a private copy for the entire callback:
   the callee can re-enter the caller or write through a captured cell. */
ZX_NATIVE_OP void zx_invoke0(ZxRuntime *r, ZxValue *result, const ZxValue *callee) {
  zx_heap_safepoint(r);
  *result = zx_call(r, *callee, NULL, 0);
}

ZX_NATIVE_OP void zx_invoke1(ZxRuntime *r, ZxValue *result, const ZxValue *callee,
                             const ZxValue *a) {
  zx_heap_safepoint(r);
  ZxValue arg = *a;
  *result = zx_call(r, *callee, &arg, 1);
}

ZX_NATIVE_OP void zx_invoke2(ZxRuntime *r, ZxValue *result, const ZxValue *callee,
                             const ZxValue *a, const ZxValue *b) {
  zx_heap_safepoint(r);
  ZxValue args[] = {*a, *b};
  *result = zx_call(r, *callee, args, 2);
}

ZX_NATIVE_OP void zx_invoke3(ZxRuntime *r, ZxValue *result, const ZxValue *callee,
                             const ZxValue *a, const ZxValue *b, const ZxValue *c) {
  zx_heap_safepoint(r);
  ZxValue args[] = {*a, *b, *c};
  *result = zx_call(r, *callee, args, 3);
}

/* Literal keys are validated program indices. Materialize them directly in
   the new record, in source order, without a temporary array of values. */
ZX_NATIVE_OP ZxValue zx_record_literal(ZxRuntime *r, const uint32_t *keys,
                                       const ZxValue *items, size_t count) {
  ZxValue record = zx_heap_value(r, ZX_OBJECT, count);
  for (size_t i = 0; i < count; i++) {
    record.heap->keys[i] = r->program.strings[keys[i]];
  }
  if (count) {
    memcpy(record.heap->items, items, count * sizeof *items);
  }
  return record;
}

#undef ZX_NATIVE_OP
#endif
