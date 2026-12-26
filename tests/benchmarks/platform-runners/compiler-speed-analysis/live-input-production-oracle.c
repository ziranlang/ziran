#define _POSIX_C_SOURCE 200809L
#include "../../../../src/compiler/codegen/block_inputs.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint32_t random_state = UINT32_C(0x529413fb);

static uint32_t random_word(void) {
  random_state ^= random_state << 13;
  random_state ^= random_state >> 17;
  random_state ^= random_state << 5;
  return random_state;
}

static void reference(uint32_t registers, uint32_t count, size_t width,
                      const uint32_t *live, const uint32_t *defined,
                      const uint32_t *last, const uint32_t *named, uint32_t *spill,
                      uint32_t *flow) {
  for (uint32_t i = 0; i < registers; ++i) {
    if (named[i] || spill[i] == UINT32_MAX) {
      continue;
    }
    unsigned uses = 0, defs = 0, first = UINT32_MAX;
    for (uint32_t b = 1; b <= count; ++b) {
      size_t at = b * width + i / 32;
      uint32_t mask = UINT32_C(1) << (i % 32);
      defs += !!(defined[at] & mask);
      if (live[at] & mask) {
        if (!uses) {
          first = b;
        }
        ++uses;
      }
      if (defs > 1 && uses > 4) {
        break;
      }
    }
    if (uses > 1 && defs == 1 && last[i] < first) {
      flow[i] = 2;
      spill[i] = UINT32_MAX;
    } else if (uses && uses <= 4) {
      flow[i] = 1;
      spill[i] = UINT32_MAX;
    }
  }
}

int main(void) {
  for (uint32_t pattern = 0; pattern < 65536; ++pattern) {
    uint32_t live[9] = {0}, defs[9] = {0}, named = 0;
    for (unsigned b = 1; b <= 8; ++b) {
      live[b] = (pattern >> (b - 1)) & 1;
      defs[b] = (pattern >> (b + 7)) & 1;
    }
    for (uint32_t last = 0; last <= 8; ++last) {
      uint32_t spill = 0, other = 0, flow = 0, expected = 0;
      reference(1, 8, 1, live, defs, &last, &named, &spill, &expected);
      block_inputs(1, 8, 1, live, defs, &last, &named, &other, &flow);
      assert(spill == other && flow == expected);
    }
  }
  for (unsigned trial = 0; trial < 20000; ++trial) {
    uint32_t registers = random_word() % 257;
    uint32_t count = random_word() % 100;
    size_t width = (registers + 31) / 32, cells = (count + 1) * width;
    uint32_t *live = calloc(cells ? cells : 1, sizeof *live);
    uint32_t *defs = calloc(cells ? cells : 1, sizeof *defs);
    uint32_t *last = calloc(registers + 1, sizeof *last);
    uint32_t *named = calloc(registers + 1, sizeof *named);
    uint32_t *spill = calloc(registers + 1, sizeof *spill);
    uint32_t *other = calloc(registers + 1, sizeof *other);
    uint32_t *flow = calloc(registers + 1, sizeof *flow);
    uint32_t *expected = calloc(registers + 1, sizeof *expected);
    assert(live && defs && last && named && spill && other && flow && expected);
    for (size_t i = 0; i < cells; ++i) {
      live[i] = random_word();
      defs[i] = random_word();
      if (trial % 3 == 0) {
        live[i] &= random_word() & random_word();
        defs[i] &= random_word() & random_word();
      }
      if (trial % 3 == 1) {
        live[i] = i / width < 6 ? random_word() : 0;
        defs[i] = i / width < 3 ? random_word() : 0;
      }
    }
    for (uint32_t i = 0; i < registers; ++i) {
      last[i] = random_word() % (count + 1);
      named[i] = random_word() % 5 == 0;
      spill[i] = other[i] = random_word() % 5 ? 0 : UINT32_MAX;
    }
    reference(registers, count, width, live, defs, last, named, spill, expected);
    block_inputs(registers, count, width, live, defs, last, named, other, flow);
    assert(!memcmp(spill, other, registers * sizeof *spill));
    assert(!memcmp(flow, expected, registers * sizeof *flow));
    free(live);
    free(defs);
    free(last);
    free(named);
    free(spill);
    free(other);
    free(flow);
    free(expected);
  }
  puts("589824 exhaustive threshold cases and 20000 dense/sparse matrices match");
  return 0;
}
