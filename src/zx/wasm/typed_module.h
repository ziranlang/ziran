#ifndef ZIRAN_ZX_WASM_TYPED_MODULE_H
#define ZIRAN_ZX_WASM_TYPED_MODULE_H
#include "zx/runtime.h"

/* Emit the numeric call graph rooted at a verified ZX function. The caller
   owns the returned buffer. A NULL result means the entire group was refused.
   The exported run function accepts the caller's current ZX depth followed by
   the portable numeric parameters. Helpers are named imports in zx.typed.v1. */
unsigned char *zx_wasm_typed_module(ZxRuntime *runtime, uint32_t id, size_t *size);
#endif
