/* Check CSS order, including source-order ties, against a total-order qsort. */
#include "ui/layout/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static Bundle bundle;

void bundle_fatal(const char *fmt, ...) {
  fputs(fmt, stderr);
  abort();
}

typedef struct {
  int order, position, id;
} Item;

static int compare(const void *left, const void *right) {
  const Item *a = left, *b = right;
  return a->order == b->order ? a->position - b->position : a->order - b->order;
}

static void run(int n, int pattern) {
  Item reference[1024];
  int source[1024], kids[1024];
  for (int i = 0; i < n; i++) {
    int id = n - 1 - i;
    int order = pattern == 0   ? i / 3
                : pattern == 1 ? -i
                : pattern == 2 ? (i * 43 % 17) - 8
                               : (i * 7919 % 65536) - 32768;
    bundle.node[id].style_id = i;
    bundle.style[i].order = order;
    source[i] = id;
    reference[i] = (Item){order, i, id};
  }
  qsort(reference, n, sizeof *reference, compare);
  int repeats = n == 1024 ? 100 : 1;
  clock_t start = clock();
  for (int trial = 0; trial < repeats; trial++) {
    memcpy(kids, source, n * sizeof *kids);
    flex_order_items(&bundle, kids, n);
  }
  double ms = 1000.0 * (clock() - start) / CLOCKS_PER_SEC;
  for (int i = 0; i < n; i++) {
    assert(kids[i] == reference[i].id);
  }
  if (repeats > 1) {
    printf("pattern %d %d %.3f ms\n", pattern, n, ms);
  }
}

int main(void) {
  for (int pattern = 0; pattern < 4; pattern++) {
    for (int n = 0; n <= 130; n++) {
      run(n, pattern);
    }
    run(1024, pattern);
  }
  return 0;
}
