/* Inject the named baseline solver through encode-differential.py. */
#include "compiler/codegen/zx01.c"
#include <assert.h>

#if defined(TEST_SSE2) && !defined(__SSE2__)
#error SSE2 required for the vector comparison
#endif

void zx_error(const char *format, ...) {
  (void)format;
  abort();
}

/* BASELINE_SOLVER */

static void joins(void) {
  unsigned char target[67], state[67], expected[67];
  for (unsigned x = 0; x < 256; x++) {
    for (unsigned y = 0; y < 256; y++) {
      size_t n = 16 + (x + y) % 49;
      /* Full, empty and sparse rows, including the high bit of each word
         and partial words. Dead positions must keep their original type. */
      for (unsigned mode = 0; mode < 3; ++mode) {
        uint32_t live[2] = {0};
        int changed = 0;
        for (size_t i = 0; i < n; i++) {
          target[i + 1] = (x + i) % 256;
          state[i + 2] = (y + 3 * i) % 256;
          expected[i] = target[i + 1];
          if (!mode || (mode == 2 && (i + x) % 7 == 0)) {
            live[i / 32] |= 1u << (i % 32);
            expected[i] = merge_states(target[i + 1], state[i + 2]);
            changed |= expected[i] != target[i + 1];
          }
        }
        assert(merge_row(target + 1, state + 2, live, n) == changed);
        assert(!memcmp(target + 1, expected, n));
        assert(!merge_row(target + 1, state + 2, live, n));
      }
    }
  }
}

static void graphs(void) {
  srand(184);
  for (unsigned trial = 0; trial < 12000; trial++) {
    ZxInstruction ops[128] = {0};
    uint32_t args[128][4] = {0}, blocks[128] = {0}, end[33] = {0};
    unsigned n = 3 + rand() % 27;
    ZxFunction f = {.registers = 8, .code = ops, .length = 4 * n};
    for (unsigned b = 1; b <= n; b++) {
      unsigned j = 4 * (b - 1);
      blocks[j] = b;
      end[b] = j + 3;
      for (unsigned k = j; k < j + 4; k++) {
        ops[k].args = args[k];
        ops[k].count = 4;
        if (k != j) {
          blocks[k] = NONE;
        }
      }
      ops[j].op = ZX_OP_NUMBER;
      args[j][0] = 1;
      double val = trial % 3 ? 1 : 2147483647;
      memcpy(args[j] + 1, &val, 8);
      ops[j + 1].op = b == 1 ? ZX_OP_NUMBER : ZX_OP_ARITH;
      if (b != 1) {
        args[j + 1][1] = rand() % 2;
        args[j + 1][3] = 1;
      }
      ops[j + 2].op = rand() % 3 ? ZX_OP_MOVE : ZX_OP_UNDEFINED;
      args[j + 2][0] = 2;
      /* Arbitrary jump targets admit multiple entries into cycles, backedges
       * to block one, unreachable islands and joins with undefined values. */
      ops[j + 3].op = b == n || rand() % 5 == 0 ? ZX_OP_JUMP : ZX_OP_BRANCH;
      args[j + 3][0] = ops[j + 3].op == ZX_OP_JUMP ? 4 * (rand() % n) : 2;
      args[j + 3][1] = 4 * (rand() % n);
    }
    unsigned char *a = original_counter_words(&f, blocks, n, end);
    unsigned char *b = counter_words(&f, blocks, n, end);
    assert(a && b && !memcmp(a, b, f.length + 1));
    free(a);
    free(b);
  }
}

int main(void) {
  joins();
  graphs();
  return 0;
}
