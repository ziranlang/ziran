/* Standalone C99 graph oracle: dominance by removing a block and testing
 * reachability, independently of the production dominator-tree algorithm. */
#include "zx/ssa.h"
#include <assert.h>
#include <stdio.h>

static int reachable(const ZxSsaBlock *blocks, uint32_t n, uint32_t target,
                     uint32_t removed) {
  unsigned char seen[8] = {0};
  uint32_t queue[8], head = 0, tail = 0;
  assert(n <= 8);
  if (removed != 0) {
    queue[tail++] = 0;
    seen[0] = 1;
  }
  while (head < tail) {
    uint32_t id = queue[head++];
    if (id == target) {
      return 1;
    }
    for (uint32_t i = 0; i < blocks[id].count; i++) {
      uint32_t to = blocks[id].edges[i];
      if (to != removed && !seen[to]) {
        queue[tail++] = to;
        seen[to] = 1;
      }
    }
  }
  return 0;
}

int main(void) {
  uint32_t checked = 0;
  /* Enumerate all two-successor graphs through four blocks, including
   * duplicate edges, self edges, backedges and irreducible cycles. */
  for (uint32_t n = 1; n <= 4; n++) {
    uint32_t choices = 1 + n * (n - 1), total = 1;
    for (uint32_t i = 0; i < n; i++) {
      total *= choices;
    }
    for (uint32_t encoded = 0; encoded < total; encoded++) {
      ZxSsaBlock blocks[4] = {{{0}, 0}};
      uint32_t value = encoded;
      for (uint32_t i = 0; i < n; i++) {
        uint32_t choice = value % choices;
        value /= choices;
        if (choice && choice < n) {
          blocks[i].count = 1;
          blocks[i].edges[0] = choice;
        } else if (choice) {
          choice -= n;
          blocks[i].count = 2;
          blocks[i].edges[0] = 1 + choice / (n - 1);
          blocks[i].edges[1] = 1 + choice % (n - 1);
        }
      }
      int all = 1;
      for (uint32_t i = 0; i < n; i++) {
        all &= reachable(blocks, n, i, UINT32_MAX);
      }
      const char *error;
      ZxSsaDominator *dom = zx_ssa_dominators(blocks, n, &error);
      assert((dom != NULL) == all);
      if (!all) {
        assert(error != NULL);
        continue;
      }
      assert(error == NULL);
      for (uint32_t from = 0; from < n; from++) {
        for (uint32_t to = 0; to < n; to++) {
          int expected = !reachable(blocks, n, to, from);
          assert(zx_ssa_dominates(dom, n, from, to) == expected);
          assert(zx_ssa_use(dom, n, from, to, 3, 4) == expected);
          assert(zx_ssa_use(dom, n, from, to, 4, 4) == (from != to && expected));
        }
      }
      assert(!zx_ssa_dominates(dom, n, n, 0));
      assert(!zx_ssa_dominates(dom, n, 0, n));
      free(dom);
      checked++;
    }
  }
  const char *error;
  ZxSsaBlock bad = {{0}, 0};
  assert(!zx_ssa_dominators(&bad, 0, &error));
  assert(!zx_ssa_dominators(&bad, UINT32_MAX, &error));
  bad.count = 3;
  assert(!zx_ssa_dominators(&bad, 1, &error));
  bad.count = 1;
  assert(!zx_ssa_dominators(&bad, 1, &error));
  bad.edges[0] = 1;
  assert(!zx_ssa_dominators(&bad, 1, &error));
  uint32_t n = 10000;
  ZxSsaBlock *chain = calloc(n, sizeof *chain);
  assert(chain);
  for (uint32_t i = 0; i + 1 < n; i++) {
    chain[i].count = 1;
    chain[i].edges[0] = i + 1;
  }
  ZxSsaDominator *dom = zx_ssa_dominators(chain, n, &error);
  assert(dom && zx_ssa_dominates(dom, n, 1, n - 1));
  assert(!zx_ssa_dominates(dom, n, n - 1, 1));
  free(dom);
  free(chain);
  printf("PASS %u reachable graphs, exhaustive dominance/SSA oracle, invalid graphs "
         "and 10000-block chain\n",
         checked);
  return 0;
}
