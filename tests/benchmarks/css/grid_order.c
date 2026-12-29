/* Wider layout benchmark: order, auto-place and size a responsive tile grid.
 * Check the resulting rectangles by source ID, independent of placement order. */
#include "ui/css/grid.h"
#include "ui/layout/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static Bundle bundle;

void bundle_fatal(const char *fmt, ...) {
  fputs(fmt, stderr);
  abort();
}

typedef struct {
  int x, y, w, h;
} Rect;

static void run(unsigned columns, unsigned rows, int mixed) {
  enum { limit = 2048, gap = 4, repeats = 50 };

  int kids[limit], expected[limit];
  Rect boxes[limit];
  CssGridItem items[limit] = {0};
  CssGridTracks horizontal = {.count = columns}, vertical = {.count = rows};
  unsigned count = columns * rows;
  assert(count <= limit);
  for (unsigned x = 0; x < columns; x++) {
    horizontal.tracks[x].max = (CssGridBreadth){1, CSS_GRID_FR};
  }
  for (unsigned y = 0; y < rows; y++) {
    vertical.tracks[y].max.unit = CSS_GRID_AUTO;
  }
  for (unsigned i = 0; i < count; i++) {
    bundle.node[i].style_id = i;
    bundle.style[i].order = mixed ? (int)(i * 43 % 17) - 8 : 0;
    bundle.style[i].height = 24 + i % 13;
  }
  /* Independent stable reference by priority bucket, then document order. */
  unsigned at = 0;
  for (int priority = -8; priority <= 8; priority++) {
    for (unsigned i = 0; i < count; i++) {
      if (bundle.style[i].order == priority) {
        expected[at++] = i;
      }
    }
  }
  assert(at == count);
  clock_t start = clock();
  for (int trial = 0; trial < repeats; trial++) {
    for (unsigned i = 0; i < count; i++) {
      kids[i] = i;
    }
    flex_order_items(&bundle, kids, count);
    unsigned cols = columns, lines = 0;
    assert(css_grid_place(items, count, &cols, &lines, 0));
    assert(cols == columns && lines == rows);
    double widths[64], heights[64], content[64] = {0};
    int width = columns * (64 + trial % 3 + gap) - gap;
    assert(css_grid_resolve(&horizontal, width, gap, NULL, NULL, widths, 64));
    for (unsigned i = 0; i < count; i++) {
      double h = bundle.style[kids[i]].height;
      if (content[items[i].y] < h) {
        content[items[i].y] = h;
      }
    }
    assert(css_grid_resolve(&vertical, -1, gap, content, content, heights, 64));
    int xs[65] = {0}, ys[65] = {0};
    for (unsigned i = 0; i < columns; i++) {
      xs[i + 1] = xs[i] + widths[i] + gap;
    }
    for (unsigned i = 0; i < rows; i++) {
      ys[i + 1] = ys[i] + heights[i] + gap;
    }
    for (unsigned i = 0; i < count; i++) {
      unsigned x = items[i].x, y = items[i].y;
      boxes[kids[i]] = (Rect){xs[x], ys[y], widths[x], heights[y]};
    }
    int top = 0, tile = 64 + trial % 3;
    for (unsigned row = 0; row < rows; row++) {
      int height = 0;
      for (unsigned col = 0; col < columns; col++) {
        int h = 24 + expected[row * columns + col] % 13;
        if (height < h) {
          height = h;
        }
      }
      for (unsigned col = 0; col < columns; col++) {
        Rect r = boxes[expected[row * columns + col]];
        assert(r.x == (int)col * (tile + gap) && r.y == top && r.w == tile &&
               r.h == height);
      }
      top += height + gap;
    }
  }
  printf("%ux%u %s %.3f ms\n", columns, rows, mixed ? "mixed" : "ordered",
         1000.0 * (clock() - start) / CLOCKS_PER_SEC);
}

int main(void) {
  for (int mixed = 0; mixed <= 1; mixed++) {
    run(5, 48, mixed);
    run(16, 64, mixed);
    run(32, 64, mixed);
  }
  return 0;
}
