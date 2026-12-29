/* Alternate both provider discovery paths on the same resident compiler bytes. */
#define _POSIX_C_SOURCE 200809L
#include "zx/image.h"
#include "zx/launch.h"
#include "zx/opcodes.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static double cpu_ms(void) {
  struct timespec t;
  if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t)) {
    exit(2);
  }
  return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

static const ZxInstruction *next_provider(const ZxFunction *fn, uint32_t *at) {
  while (*at < fn->length) {
    const ZxInstruction *ins = fn->code + (*at)++;
    unsigned op = ins->op;
    if (op == ZX_OP_NATIVE || op == ZX_OP_SERVICE || op == ZX_OP_VALUE_SERVICE ||
        op == ZX_OP_BUILTIN) {
      return ins;
    }
  }
  return NULL;
}

int main(int argc, char **argv) {
  FILE *file = argc == 2 ? fopen(argv[1], "rb") : NULL;
  if (!file || fseek(file, 0, SEEK_END)) {
    return 2;
  }
  long size = ftell(file);
  if (size <= 0 || fseek(file, 0, SEEK_SET)) {
    return 2;
  }
  unsigned char *bytes = malloc(size);
  if (!bytes || fread(bytes, 1, size, file) != (size_t)size || fclose(file)) {
    return 2;
  }
  ZxRuntime full = {0};
  zx_load_static(&full, bytes, size);
  uint32_t count = full.program.function_count;
  unsigned char *index = calloc(count / 8 + 1, 1);
  if (!index) {
    return 2;
  }
  for (uint32_t i = 0; i < count; i++) {
    if (next_provider(full.program.functions + i, &(uint32_t){0})) {
      index[i / 8] |= 1u << (i % 8);
    }
  }
  puts("round,mode,cpu_ms,decoded_functions,instructions");
  for (int round = 0; round <= 12; round++) {
    for (int slot = 0; slot < 2; slot++) {
      int indexed = (round + slot) % 2;
      ZxRuntime r = {0};
      double start = cpu_ms();
      if (indexed) {
        zx_load_indexed_providers(&r, bytes, size);
      } else {
        zx_load_resident(&r, bytes, size, NULL);
      }
      if (r.program.function_count != count) {
        return 1;
      }
      for (uint32_t i = 0; i < count; i++) {
        if (index[i / 8] & (1u << (i % 8))) {
          zx_ready_function(&r, i);
        }
      }
      double elapsed = cpu_ms() - start;
      size_t decoded = 0, instructions = 0;
      for (uint32_t i = 0; i < count; i++) {
        const ZxFunction *fn = r.program.functions + i,
                         *ref = full.program.functions + i;
        if (fn->code) {
          decoded++;
          instructions += fn->length;
        }
        /* Lazy decoding can specialize unrelated operations. Compare the
           ordered provider calls by binding name or builtin number. */
        uint32_t x = 0, y = 0;
        for (;;) {
          const ZxInstruction *a = next_provider(fn, &x), *b = next_provider(ref, &y);
          if (!a && !b) {
            break;
          }
          if (!a || !b || a->op != b->op || a->count != b->count) {
            return 1;
          }
          if (a->op == ZX_OP_BUILTIN
                  ? a->args[1] != b->args[1]
                  : zx_string_order(r.program.strings[a->args[1]],
                                    full.program.strings[b->args[1]]) != 0) {
            return 1;
          }
        }
      }
      printf("%d,%s,%.6f,%zu,%zu\n", round, indexed ? "indexed" : "resident", elapsed,
             decoded, instructions);
      zx_dispose(&r);
    }
  }
  zx_dispose(&full);
  free(index);
  free(bytes);
  return 0;
}
