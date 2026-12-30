#ifndef ZIRAN_ZX_WASM_TRANSLATE_H
#define ZIRAN_ZX_WASM_TRANSLATE_H
#include "zx/runtime.h"

/* One function to translate, entered at instruction ENTRY. Zero is the
   ordinary call; the start of a loop takes over a running interpreted call,
   whose registers already hold every value. */
typedef struct {
  uint32_t function, entry;
  /* Continues a call that Asyncify suspended at ENTRY. */
  unsigned char resumes;
  /* Set for a function that cannot be translated. Its body must not run. */
  unsigned char refused;
} ZxWasmRequest;

typedef struct {
  uint32_t function, at, op;
  const char *reason;
} ZxWasmRefusal;

extern ZxWasmRefusal zx_wasm_refusal;

/* Whether the engine is built with Asyncify. Bodies then return when a call below them
   suspends. They go on in the body of zx_wasm_continuation, or in a second one made for
   that place. */
#ifdef ZX_WASM_ASYNCIFY
enum { ZX_WASM_SUSPENDS = 1 };
#else
enum { ZX_WASM_SUSPENDS = 0 };
#endif

/* Whether bodies are left while a call below them waits (ZX_RESUMABLE). All that such a
   call needs is in its frame then, and a body that begins after it goes on. */
#ifdef ZX_RESUMABLE
enum { ZX_WASM_LEAVES = 1 };
#else
enum { ZX_WASM_LEAVES = 0 };
#endif

typedef struct {
  unsigned char *bytes;
  size_t size;
  /* The engine functions the module imports, as function table indices. The
     host passes them in this order as "f"."0", "f"."1" and so on. */
  uint32_t *imports, import_count;
  /* Memory the code uses as long as it can run. */
  uint32_t *places;
} ZxWasmModule;

int zx_wasm_adapter(ZxRuntime *, uint32_t id, uint32_t target, uint32_t first,
                    ZxWasmModule *);

/* Translate verified functions into one WebAssembly module that fills table
   slots FIRST, FIRST + 1, ... with their bodies. The interpreter keeps running
   those that are refused. Zero without a module, also when all are refused. */
int zx_wasm_translate(ZxRuntime *, ZxWasmRequest *, uint32_t count, uint32_t first,
                      ZxWasmModule *);
/* A small module whose one body goes on with any suspended call: it repeats what the
   call stopped in and gives the rest to the interpreter. */
int zx_wasm_continuation(ZxRuntime *, uint32_t slot, ZxWasmModule *);
/* Frees what only linking needs. */
void zx_wasm_module_linked(ZxWasmModule *);
/* Frees a module that was not linked. */
void zx_wasm_module_free(ZxWasmModule *);

#endif
