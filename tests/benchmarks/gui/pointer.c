/* Pointer movement over nested rows. Build with the command in pointer.sh. */
#include "ui/pointer.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <time.h>

static Bundle gallery;

void bundle_fatal(const char *format, ...) {
  va_list args;
  va_start(args, format);
  vfprintf(stderr, format, args);
  va_end(args);
  abort();
}

int main(void) {
  Bundle *b = &gallery;

  enum { depth = 12, rows = 80, trials = 10000 };

  b->nnode = depth + rows * 4;
  for (int i = 0; i < b->nnode; i++) {
    Node *n = &b->node[i];
    n->parent = i < depth ? i - 1 : depth - 1;
    if (i >= depth) {
      n->x = (i - depth) % 4 * 100;
      n->y = (i - depth) / 4 * 100;
      n->w = n->h = 96;
      n->clipped = 1;
      n->clip = (AppClip){0, 0, 400, 800};
    }
  }
  for (int sample = 0; sample < 7; sample++) {
    clock_t start = clock();
    for (int i = 0; i < trials; i++) {
      int tile = i % 32;
      int hit = ui_pointer_hit(b, tile % 4 * 100 + 50, tile / 4 * 100 + 50);
      assert(hit == depth + tile);
    }
    printf("%.3f us/hit\n", (clock() - start) * 1e6 / CLOCKS_PER_SEC / trials);
  }
  Node *first = &b->node[depth];
  assert(ui_pointer_hit(b, 98, 50) == -1);
  first->press_slop[1] = 3;
  assert(ui_pointer_hit(b, 98, 50) == depth);
  assert(ui_pointer_hit(b, 10, 810) == -1);
  first->shape_count = 1;
  first->shape = (AppShape){.kind = APP_SHAPE_CIRCLE, .w = 96, .h = 96};
  assert(ui_pointer_hit(b, 1, 1) == -1);
  assert(ui_pointer_hit(b, 48, 48) == depth);
  first->shape_count = 0;
  first->style_id = 1;
  b->style[1].pointer_events = 1;
  assert(ui_pointer_hit(b, 48, 48) == -1);
  first->style_id = 0;
  /* A transformed ancestor can bring a box under the pointer. */
  Node *parent = &b->node[depth - 1];
  parent->transformed = 1;
  parent->transform[0] = parent->transform[3] = 1;
  parent->transform[4] = 120;
  assert(ui_pointer_hit(b, 122, 50) == depth);
  assert(ui_pointer_hit(b, 10, 50) == -1);
  return 0;
}
