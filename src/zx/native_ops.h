#ifndef ZIRAN_ZX_NATIVE_OPS_H
#define ZIRAN_ZX_NATIVE_OPS_H

#include "heap.h"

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

ZX_NATIVE_OP void zx_load_global(ZxRuntime *r, ZxValue *result, uint32_t module,
                                 uint32_t slot) {
  *result = *zx_global(r, module, slot);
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
