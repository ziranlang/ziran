/* Ahead-of-time translation of numeric functions on the compiler host.
   No browser heap, addresses, table slots or C frame offsets cross this ABI. */
#include "typed_module.h"
#include <string.h>

static const char *const helpers[] = {
    "zx_ir_typed_trap", "zx_ir_missing_return", "zx_wasm_word", "zx_wasm_remainder",
    "zx_wasm_power",    "zx_wasm_fmodf",        "zx_wasm_fmod"};

static uint32_t helper_id(const char *name) {
  for (uint32_t i = 0; i < sizeof helpers / sizeof *helpers; i++) {
    if (!strcmp(name, helpers[i])) {
      return i;
    }
  }
  return UINT32_MAX;
}

#define ZX_WASM_TYPED_MODULE
#include "function.h"

unsigned char *zx_wasm_typed_module(ZxRuntime *runtime, uint32_t id, size_t *size) {
  Module m = {.r = runtime};
  Bytes bytes = {0};
  *size = 0;
  int good = id < runtime->program.function_count && typed_function(&m, id) == 0;
  uint32_t count = m.typed_count;
  Body *bodies = good ? calloc(count, sizeof *bodies) : NULL;
  good = good && bodies;
  for (uint32_t i = 0; good && i < count; i++) {
    const ZxFunction *f = runtime->program.functions + m.typed[i];
    for (uint32_t pc = 0; good && pc < f->length; pc++) {
      switch (f->code[pc].op) {
      case ZX_OP_GLOBAL_GET:
      case ZX_OP_GLOBAL_SET:
      case ZX_OP_TYPED_LOAD:
      case ZX_OP_TYPED_STORE:
      case ZX_OP_TYPED_MEMORY:
        good = 0;
        break;
      }
    }
    good =
        good && function(&m, m.typed[i], 0, 1, 0, bodies + i) && m.typed_count == count;
  }
  for (uint32_t i = 0; good && i < m.import_count; i++) {
    good = m.imports[i].pointer < sizeof helpers / sizeof *helpers;
  }
  if (good) {
    assemble(&m, bodies, count, 0, 0, &bytes);
  }
  for (uint32_t i = 0; bodies && i < count; i++) {
    body_free(bodies + i);
  }
  free(bodies);
  free(m.typed);
  free(m.signatures);
  free(m.imports);
  if (!good || bytes.failed) {
    free(bytes.data);
    return NULL;
  }
  *size = bytes.used;
  return bytes.data;
}
