/* Record every call using the public cleverWASM x86-64 JIT API. */
#define _POSIX_C_SOURCE 200809L
#include "x86_64_jit.h"
#include "cw_interp.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t ticks(void) {
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts)) {
    exit(1);
  }
  return (uint64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

static uint32_t identity(void *ctx, uint32_t id, const uint64_t *args, uint32_t count,
                         uint64_t *results, uint32_t size) {
  (void)ctx;
  if (id || count != 1 || size != 1) {
    return 24;
  }
  results[0] = args[0];
  return 0;
}

int main(int argc, char **argv) {
  if (argc < 5 || argc > 6) {
    return 1;
  }
  FILE *file = fopen(argv[1], "rb");
  if (!file || fseek(file, 0, SEEK_END)) {
    return 1;
  }
  long size = ftell(file);
  if (size <= 0 || fseek(file, 0, SEEK_SET)) {
    return 1;
  }
  size_t len = (size_t)size;
  uint8_t *bytes = malloc(len);
  if (!bytes || fread(bytes, 1, len, file) != len) {
    return 1;
  }
  fclose(file);
  CwJit jit;
  if (cw_jit_init(&jit, CW_JIT_DEFAULT_VM_WORDS, 128u << 20)) {
    return 1;
  }
  int imported = atoi(argv[4]);
  if (imported) {
    cw_jit_set_host_fn(&jit, identity, NULL);
  }
  if (cw_jit_load_with_start_fuel(&jit, bytes, len, 100000000) ||
      cw_jit_compile(&jit, bytes, len)) {
    return 2;
  }
  uint32_t func = clever_wasm_find_export(bytes, len, jit.vm, jit.vm_words,
                                          (const uint8_t *)argv[2], strlen(argv[2]));
  if (func == UINT32_MAX || !cw_jit_native(&jit, func)) {
    return 3;
  }
  /* Imports precede defined functions. Check each definition individually. */
  for (uint32_t i = imported; i < jit.image->meta[CW_META_NFUNCS]; i++) {
    if (!cw_jit_native(&jit, i)) {
      return 3;
    }
  }
  uint64_t arg = argc == 6 ? strtoull(argv[5], NULL, 0) : 0;
  int calls = atoi(argv[3]);
  for (int i = 0; i < calls; i++) {
    uint64_t result[8];
    uint32_t count = 0;
    uint64_t start = ticks();
    uint32_t status = cw_jit_call(&jit, func, &arg, argc - 5, 0, result, &count);
    uint64_t elapsed = ticks() - start;
    if (status || count != 1) {
      return 4;
    }
    printf("{\"value\":%" PRIu32 ",\"ns\":%" PRIu64 "}\n", (uint32_t)result[0],
           elapsed);
  }
  cw_jit_free(&jit);
  free(bytes);
  return 0;
}
