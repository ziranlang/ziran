#ifndef ZIRAN_ZX_WASM_TYPED_MODULE_H
#define ZIRAN_ZX_WASM_TYPED_MODULE_H
#include "zx/runtime.h"

/* Emit the numeric call graph rooted at a verified ZX function. The caller
   owns the returned buffer. A NULL result means the entire group was refused.
   The exported run function accepts the caller's current ZX depth followed by
   the portable numeric parameters. Helpers are named imports in zx.typed.v1. */
unsigned char *zx_wasm_typed_module(ZxRuntime *runtime, uint32_t id, size_t *size);
/* Each root is exported as run, run1, run2, ... in the supplied order.
   Shared callees appear only once. Root ids must be strictly increasing. */
unsigned char *zx_wasm_typed_group(ZxRuntime *, const uint32_t *ids, uint32_t count,
                                   size_t *size);

/* Optional snapshot of unlinked bodies from the same writer version. The
   caller verifies previous against its digest and frees next after use. */
typedef struct {
  const unsigned char *previous;
  size_t previous_size, limit;
  unsigned char *next;
  size_t next_size;
  uint32_t reused;
} ZxWasmTypedCache;

unsigned char *zx_wasm_typed_incremental(ZxRuntime *, const uint32_t *ids,
                                         uint32_t count, size_t *size,
                                         ZxWasmTypedCache *);
#endif
