#ifndef ZIRAN_ZX_SSA_H
#define ZIRAN_ZX_SSA_H

/* Language-neutral graph dominance and SSA availability. No wire bytes are
 * reinterpreted, no recursion, and no compiler/runtime/provider dependencies.
 * The caller supplies bounded successor lists; the returned tree is owned. */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>

typedef struct {
  uint32_t edges[2], count;
} ZxSsaBlock;

typedef struct {
  uint32_t rank, parent, first, next, begin, end;
} ZxSsaDominator;

typedef struct {
  uint32_t from, next;
} ZxSsaPredecessor;

static inline ZxSsaDominator *zx_ssa_dominators(const ZxSsaBlock *blocks, uint32_t n,
                                                const char **error) {
  *error = NULL;
  if (!n || n > UINT32_MAX / 2 || sizeof(ZxSsaDominator) > SIZE_MAX / n ||
      2 * sizeof(ZxSsaPredecessor) > SIZE_MAX / n) {
    *error = "invalid block count";
    return NULL;
  }
  for (uint32_t i = 0; i < n; i++) {
    if (blocks[i].count > 2) {
      *error = "invalid successor count";
      return NULL;
    }
    for (uint32_t j = 0; j < blocks[i].count; j++) {
      if (!blocks[i].edges[j] || blocks[i].edges[j] >= n) {
        *error = "invalid branch target";
        return NULL;
      }
    }
  }
  ZxSsaDominator *dom = calloc(n, sizeof *dom);
  uint32_t *order = malloc((size_t)n * sizeof *order);
  uint32_t *stack = malloc((size_t)n * sizeof *stack);
  ZxSsaPredecessor *edges = calloc(n, 2 * sizeof *edges);
  if (!dom || !order || !stack || !edges) {
    *error = "out of memory";
    goto fail;
  }
  uint32_t size = 1, left = n;
  stack[0] = 0;
  dom[0].parent = UINT32_MAX;
  while (size) {
    uint32_t id = stack[size - 1];
    const ZxSsaBlock *b = &blocks[id];
    if (dom[id].next == b->count) {
      dom[id].rank = --left;
      order[left] = id;
      size--;
      continue;
    }
    uint32_t i = dom[id].next++, child = b->edges[i], edge = id * 2 + i;
    edges[edge] = (ZxSsaPredecessor){id, dom[child].first};
    dom[child].first = edge + 1;
    if (!dom[child].parent) {
      dom[child].parent = UINT32_MAX;
      stack[size++] = child;
    }
  }
  if (left) {
    *error = "unreachable block";
    goto fail;
  }
  /* In reverse postorder at least one incoming edge is already known.
     Intersect the predecessor chains until backedges stop changing them. */
  dom[0].parent = 0;
  int changed;
  do {
    changed = 0;
    for (uint32_t i = 1; i < n; i++) {
      ZxSsaDominator *b = dom + order[i];
      uint32_t idom = UINT32_MAX;
      for (uint32_t k = b->first; k; k = edges[k - 1].next) {
        uint32_t j = edges[k - 1].from;
        if (dom[j].parent == UINT32_MAX) {
          continue;
        }
        if (idom == UINT32_MAX) {
          idom = j;
        }
        while (j != idom) {
          if (dom[j].rank > dom[idom].rank) {
            j = dom[j].parent;
          } else {
            idom = dom[idom].parent;
          }
        }
      }
      if (b->parent != idom) {
        b->parent = idom;
        changed = 1;
      }
    }
  } while (changed);

  /* Number subtrees for constant-time dominance checks, without recursion. */
  for (uint32_t i = 0; i < n; ++i) {
    dom[i].first = 0;
  }
  for (uint32_t i = 1; i < n; ++i) {
    ZxSsaDominator *parent = dom + dom[i].parent;
    dom[i].next = parent->first;
    parent->first = i;
  }
  uint32_t stamp = 1;
  stack[size++] = 0;
  while (size) {
    ZxSsaDominator *b = dom + stack[size - 1];
    if (b->first) {
      uint32_t child = b->first;
      b->first = dom[child].next;
      dom[child].begin = stamp++;
      stack[size++] = child;
    } else {
      b->end = stamp;
      size--;
    }
  }
  free(order);
  free(stack);
  free(edges);
  return dom;
fail:
  free(order);
  free(stack);
  free(edges);
  free(dom);
  return NULL;
}

static inline int zx_ssa_dominates(const ZxSsaDominator *dom, uint32_t n, uint32_t from,
                                   uint32_t to) {
  return from < n && to < n && dom[from].begin <= dom[to].begin &&
         dom[to].begin < dom[from].end;
}

/* IDs follow serialized block order, but cross-block definitions may be
 * serialized later than their uses. Same-block definitions must precede use. */
static inline int zx_ssa_use(const ZxSsaDominator *dom, uint32_t n,
                             uint32_t definition_block, uint32_t use_block, uint32_t id,
                             uint32_t available) {
  if (definition_block == use_block) {
    return definition_block < n && id < available;
  }
  return zx_ssa_dominates(dom, n, definition_block, use_block);
}

#endif
