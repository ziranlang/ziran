#include "zx/runtime.h"
#include "zx/ops01.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#define NONE UINT32_MAX

enum { FLOW_SIGNED = 0x40, FLOW_UNSIGNED = 0x41, FLOW_WORD = 0x42 };

void zx_error(const char *message, ...) {
  abort();
}

/* Count requested live heap bytes independently of allocator overhead and RSS. */
static size_t live, peak;

static void *tracked(size_t bytes, int zero) {
  size_t *p = zero ? calloc(1, bytes + sizeof *p) : malloc(bytes + sizeof *p);
  assert(p);
  *p = bytes;
  live += bytes;
  if (live > peak) {
    peak = live;
  }
  return p + 1;
}

static void release(void *ptr) {
  if (ptr) {
    size_t *p = (size_t *)ptr - 1;
    live -= *p;
    free(p);
  }
}

#define malloc(n) tracked(n, 0)
#define calloc(n, s) tracked((n) * (s), 1)
#define free(p) release(p)
/* implementations */
/* graphs */

static uint32_t seed = 71327;

static uint32_t draw(void) {
  seed ^= seed << 13;
  seed ^= seed >> 17;
  seed ^= seed << 5;
  return seed;
}

static void number(ZxInstruction *op, double d) {
  uint64_t bits;
  memcpy(&bits, &d, sizeof bits);
  op->args[1] = bits;
  op->args[2] = bits >> 32;
}

static void check(uint32_t n, uint32_t trial) {
  uint32_t a[128][4] = {0}, blocks[129] = {0}, end[5] = {0};
  ZxInstruction code[128];
  uint32_t pc = 0;
#define EMIT(kind, d, x, y, z)                                                         \
  do {                                                                                 \
    code[pc] = (ZxInstruction){ZX_OP_##kind, 4, a[pc]};                                \
    a[pc][0] = (d);                                                                    \
    a[pc][1] = (x);                                                                    \
    a[pc][2] = (y);                                                                    \
    a[pc][3] = (z);                                                                    \
    pc++;                                                                              \
  } while (0)
  blocks[0] = 1;
  EMIT(NUMBER, 0, 0, 0, 0);
  number(code, (int)(draw() % 41) - 20);
  EMIT(NUMBER, 1, 0, 0, 0);
  number(code + 1, 1);
  EMIT(NUMBER, 2, 0, 0, 0);
  number(code + 2, trial % 2 ? 2147483648.0 : 33);
  for (uint32_t r = 6; r < n && r < 80; r++) {
    if (draw() % 8 < trial % 9) {
      EMIT(NUMBER, r, 0, 0, 0);
      number(code + pc - 1, -0.0);
    }
  }
  end[1] = pc - 1;
  uint32_t loop = pc;
  blocks[pc] = 2;
  EMIT(MOVE, 3, 0, 0, 0);
  EMIT(MOVE, 4, 3, 0, 0);
  if (trial % 3 == 0) {
    EMIT(UNDEFINED, 3, 0, 0, 0);
  }
  if (trial % 3 == 1) {
    EMIT(NUMBER, 3, 0, 0, 0);
    number(code + pc - 1, 17);
  }
  if (trial % 11 == 0) {
    EMIT(MOVE, 5, 4, 0, 0);
    EMIT(STRING, 5, 0, 0, 0);
  }
  if (trial % 5 == 0) {
    EMIT(CLEAR, 5, n - 5, 0, 0);
  }
  EMIT(ARITH, 5, 8 + trial % 4, 4, trial % 7 ? 2 : 6);
  EMIT(BRANCH, 5, pc + 3, 0, 0);
  end[2] = pc - 1;
  blocks[pc] = 3;
  EMIT(ARITH, 0, trial % 2, 0, 1);
  EMIT(JUMP, loop, 0, 0, 0);
  end[3] = pc - 1;
  blocks[pc] = 4;
  EMIT(ARITH, n - 1, 0, 4, draw() % n);
  EMIT(RETURN, 0, 0, 0, 0);
  end[4] = pc - 1;
  ZxFunction f = {.registers = n, .length = pc, .code = code};
  unsigned char *before = original_counter_words(&f, blocks, 4, end),
                *after = counter_words(&f, blocks, 4, end);
  assert(!!before == ((n + 1) * 5 <= COUNTER_CELLS));
  assert(!!before == !!after && (!before || !memcmp(before, after, pc + 1)));
  free(before);
  free(after);
}

/* Three blocks allow an exact 2^20-cell matrix. Only the two highest
 * registers remain candidates in the sparse case. */
static void boundary(uint32_t n, int sparse) {
  uint32_t len = sparse ? n + 2 : 4;
  uint32_t(*a)[4] = calloc(len, sizeof *a), *blocks = calloc(len + 1, sizeof *blocks),
  end[4] = {0};
  ZxInstruction *code = calloc(len, sizeof *code);
  uint32_t pc = 0;
  blocks[0] = 1;
  if (sparse) {
    for (uint32_t i = 0; i < n - 2; i++) {
      EMIT(STRING, i, 0, 0, 0);
    }
  }
  EMIT(NUMBER, n - 2, 0, 0, 0);
  number(code + pc - 1, 1);
  end[1] = pc - 1;
  blocks[pc] = 2;
  EMIT(ARITH, n - 1, 0, n - 2, n - 2);
  end[2] = pc - 1;
  blocks[pc] = 3;
  EMIT(MOVE, n - 2, n - 1, 0, 0);
  EMIT(RETURN, n - 2, 0, 0, 0);
  end[3] = pc - 1;
  ZxFunction f = {.registers = n, .length = pc, .code = code};
  size_t initial = live;
  peak = initial;
  unsigned char *before = original_counter_words(&f, blocks, 3, end);
  size_t first = peak - initial;
  peak = live;
  size_t current = live;
  unsigned char *after = counter_words(&f, blocks, 3, end);
  assert(!!before == ((n + 1) * 4 <= COUNTER_CELLS));
  assert(!!before == !!after &&
         (!before || (!memcmp(before, after, pc + 1) && after[pc - 2] == FLOW_WORD)));
  printf("cells=%u sparse=%d peak_bytes=%zu,%zu\n", (n + 1) * 4, sparse, first,
         peak - current);
  free(before);
  free(after);
  free(code);
  free(blocks);
  free(a);
  assert(!live);
}

int main(void) {
  graphs();
  for (int delta = -1; delta <= 1; delta++) {
    boundary(COUNTER_CELLS / 4 - 1 + delta, 1);
  }
  boundary(COUNTER_CELLS / 4 - 1, 0);
  for (uint32_t i = 0; i < 3000; i++) {
    check(7 + draw() % 73, i);
  }
  check(COUNTER_CELLS / 5 - 1, 0);
  check(COUNTER_CELLS / 5, 0);
  puts("15006 counter comparisons passed");
}
