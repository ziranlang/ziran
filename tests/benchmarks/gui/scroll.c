/* Time retained scrolling and verify clip placement on both paths. */
#include "ui/layout/internal.h"
#include "ui/scroll.h"
#include <assert.h>
#include <stdio.h>
#include <time.h>

static Bundle gallery;

int main(void) {
  enum { tiles = 320, trials = 10000 };

  Bundle *b = &gallery;
  Node *port = &b->node[0];
  port->parent = -1;
  port->w = 400;
  port->h = 800;
  b->style[0].overflow_x = b->style[0].overflow_y = OVERFLOW_AUTO;
  ScrollBox box = {.content = {.to = {.paint = tiles, .image = tiles}}};
  UiScroll state = {&box};
  AppScrollPaint paint = {0};
  for (int i = 0; i < tiles; i++) {
    b->scene.paint[i] = (AppPaint){
        .kind = PaintImage, .index = i, .clipped = 1, .clip = {0, 0, 400, 800}};
    b->scene.image[i].y = i / 4 * 100;
  }
  b->scene.paint[1].shape_count = 1;
  for (int mode = SCROLL_SIMPLE; mode <= SCROLL_PAN; mode++) {
    box.retained = mode;
    for (int sample = 0; sample < 7; sample++) {
      clock_t start = clock();
      for (int i = 0; i < trials; i++) {
        box.y = (i & 1) ? 0 : 48;
        if (mode == SCROLL_PAN) {
          assert(ui_scroll_pan(b, &state) == &box);
        } else {
          assert(ui_scroll_reposition(b, &state, &paint));
        }
        assert(b->scene.paint[1].clip.y == 0);
        assert(b->scene.paint[1].shape.y == -box.y);
        assert(b->scene.image[4].y == 100 - box.y);
      }
      printf("%s %.3f us/scroll\n", mode == SCROLL_PAN ? "pan" : "simple",
             (clock() - start) * 1e6 / CLOCKS_PER_SEC / trials);
    }
  }
  uint16_t child = 1;
  port->kids = &child;
  port->nkids = 1;
  b->node[1].y = 30;
  ScrollClip clipped[] = {{.index = 2, .clip = {0, 30, 60, 80}},
                          {.index = 1, .clip = {0, 30, 60, 80}}};
  box.clips = clipped;
  box.paint_clips = 1;
  box.clip_count = 2;
  box.y = 50;
  assert(ui_scroll_pan(b, &state) == &box);
  assert(b->scene.paint[2].clip.y == 0 && b->scene.paint[2].clip.h == 60);
  assert(b->scene.paint[3].clip.h == 800);
  assert(b->node[1].y == -20 && b->node[1].clip.h == 60);
  box.y = 10;
  assert(ui_scroll_pan(b, &state) == &box);
  assert(b->scene.paint[2].clip.y == 20 && b->scene.paint[2].clip.h == 80);
  assert(b->node[1].y == 20 && b->node[1].clip.y == 20);
  layout_scene_shift(b, box.content.from, box.content.to, 3, 5);
  assert(b->scene.paint[2].clip.x == 3 && b->scene.paint[2].clip.y == 25);
  assert(b->scene.paint[1].shape.x == 3 && b->scene.paint[1].shape.y == -5);
}
