#ifndef ZIRAN_LIVENESS_H
#define ZIRAN_LIVENESS_H

/* Edge 2*b + i is successor i of block b. Block IDs are bounded by the
 * instruction count, which lower_function limits to UINT32_MAX / 4. */
typedef struct {
  uint32_t head, link[2], pending;
} LiveLinks;

static int live_merge(Lower *l, const uint32_t *defined, uint32_t b, uint32_t x,
                      uint32_t y) {
  size_t width = l->width;
  uint32_t *row = l->live + b * width;
  const uint32_t *left = l->live + x * width, *right = l->live + y * width;
  const uint32_t *kill = defined + b * width;
  uint32_t changed = 0;
  for (size_t w = 0; w < width; w++) {
    uint32_t add = (left[w] | right[w]) & ~kill[w] & ~row[w];
    row[w] |= add;
    changed |= add;
  }
  return changed != 0;
}

static uint32_t live_notify(LiveLinks *links, uint32_t b, uint32_t top) {
  for (uint32_t edge = links[b].head; edge;) {
    LiveLinks *pred = &links[edge / 2];
    if (!pred->pending) {
      pred->pending = top;
      top = edge / 2;
    }
    edge = pred->link[edge % 2];
  }
  return top;
}

static void live_fixed_point(Lower *l, uint32_t count, const uint32_t *end,
                             const uint32_t *defined) {
  if (!l->width) {
    return;
  }
  LiveLinks *links = NULL;
  uint32_t top = UINT32_MAX, limit = 0;
  /* Above the highest backward edge, one reverse visit is final. Below it,
   * link each predecessor as it is visited. A change schedules only blocks
   * that have already read this row. The rest will read it on their turn. */
  for (uint32_t b = count; b; b--) {
    uint32_t x, y;
    live_edges(l, end[b], &x, &y);
    if (!links && ((x && x < b) || (y && y < b))) {
      limit = b;
      size_t rows = (size_t)limit + 1;
      if (rows > SIZE_MAX / sizeof *links) {
        zx_error("ZX01 liveness graph too large");
      }
      links = calloc(rows, sizeof *links);
      if (!links) {
        zx_error("out of memory");
      }
    }
    if (links) {
      if (x && x <= limit && x != b) {
        links[b].link[0] = links[x].head;
        links[x].head = 2 * b;
      }
      if (y && y <= limit && y != b && y != x) {
        links[b].link[1] = links[y].head;
        links[y].head = 2 * b + 1;
      }
    }
    if (live_merge(l, defined, b, x, y) && links) {
      top = live_notify(links, b, top);
    }
  }
  while (top != UINT32_MAX) {
    uint32_t b = top, x, y;
    top = links[b].pending;
    links[b].pending = 0;
    live_edges(l, end[b], &x, &y);
    if (live_merge(l, defined, b, x, y)) {
      top = live_notify(links, b, top);
    }
  }
  free(links);
}
#endif
