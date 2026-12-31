/* Ahead-of-time translation of numeric functions on the compiler host.
   No browser heap, addresses, table slots or C frame offsets cross this ABI. */
#include "typed_module.h"
#include <string.h>

static const char *const helpers[] = {
    "zx_ir_typed_trap", "zx_ir_missing_return", "zx_wasm_word", "zx_wasm_remainder",
    "zx_wasm_power",    "zx_wasm_fmodf",        "zx_wasm_fmod", "zx_memory_base",
    "zx_memory_size",   "zx_wasm_memory_check", "zx_ir_memory"};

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
  return zx_wasm_typed_group(runtime, &id, 1, size);
}

unsigned char *zx_wasm_typed_group(ZxRuntime *runtime, const uint32_t *ids,
                                   uint32_t roots, size_t *size) {
  Module m = {.r = runtime, .root_count = roots};
  Bytes bytes = {0};
  *size = 0;
  if (!ids || !roots || roots > runtime->program.function_count) {
    return NULL;
  }
  m.roots = calloc(roots, sizeof *m.roots);
  int good = m.roots != NULL;
  for (uint32_t i = 0; good && i < roots; i++) {
    good = ids[i] < runtime->program.function_count && (!i || ids[i - 1] < ids[i]) &&
           (m.roots[i] = typed_function(&m, ids[i])) != UINT32_MAX;
  }
  uint32_t count = m.typed_count;
  Body *bodies = good ? calloc(count, sizeof *bodies) : NULL;
  good = good && bodies;
  for (uint32_t i = 0; good && i < count; i++) {
    const ZxFunction *f = runtime->program.functions + m.typed[i];
    for (uint32_t pc = 0; good && pc < f->length; pc++) {
      switch (f->code[pc].op) {
      case ZX_OP_GLOBAL_GET:
      case ZX_OP_GLOBAL_SET:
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
  free(m.roots);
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
