/* Link with the Linux scene fixture sources in tests/windows/pixels.py,
 * replacing scene_pixels.c with this file. No GL context or display needed. */
#include "platform/gpu/internal.h"
#include "ui/css/border_types.h"
#include <assert.h>
#include <stdio.h>
#include <time.h>

int main(void) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = 360;
  a->h = 660;
  GpuCapture provider = {.scale = 2};
  for (int i = 0; i < 33; i++) {
    AppRect *r = &a->rect[a->nrect++];
    *r = (AppRect){.x = 150 + 60 * (i % 3), .y = 60 * (i / 3) + 16, .w = 28, .h = 28};
    a->paint[a->npaint++] = (AppPaint){.kind = PaintRect, .index = i};
    r->css_box.active = 1;
    for (int e = 0; e < 4; e++) {
      r->css_box.shape[e] = 1;
      r->css_box.radius[2 * e] = r->css_box.radius[2 * e + 1] = 14;
      r->css_box.width[e] = 1;
      r->css_box.style[e] = CSS_BORDER_SOLID;
    }
  }
  for (int n = 0; n < 21; n++) {
    for (int i = 0; i < a->nrect; i++) {
      AppRect *r = &a->rect[i];
      r->color = 0x204060 + (11 * n + i / 3) * 257;
      for (int e = 0; e < 4; e++) {
        r->css_box.color[e] = style_argb(r->color);
      }
    }
    for (int repeat = 0; repeat < 2; repeat++) {
      char error[128];
      clock_t start = clock();
      GpuScene *scene = gpu_scene_capture(a, &provider, error, sizeof error);
      clock_t elapsed = clock() - start;
      assert(scene && scene->vertex_count > 0);
      printf("%d,%d,%zu,%.3f\n", n, repeat, scene->texture_count,
             1e6 * elapsed / CLOCKS_PER_SEC);
      gpu_scene_destroy(scene);
    }
  }
  free(a);
}
