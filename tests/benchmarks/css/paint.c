/* Compare tiled CSS box painting with independently rasterized scanlines. */
#include "app.h"
#include "ui/css/border.h"
#include "ui/css/gradient.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

enum { stride = 800, height = 240, tile = 512 };

static uint32_t image[height][stride], reference[height][stride];

static void render(const AppRect *box, int premultiply) {
  for (int x = 0; x < box->w; x += tile) {
    int width = box->w - x < tile ? box->w - x : tile;
    assert(
        css_border_raster(box, x, 0, width, box->h, &image[0][x], stride, premultiply));
  }
}

static void run(const char *name, const char *css, int width, int h, int radius,
                int side, int repeat, int inset, int premultiply) {
  CssNumericContext context = {16, 16, 1000, 760, 0};
  CssGradient gradient;
  assert(css_gradient_read(css, NULL, NULL, &context, &gradient));
  AppRect box = {
      .w = width, .h = h, .color = STYLE_TRANSPARENT, .background_gradient = &gradient};
  CssBorderPaint *b = &box.css_box;
  b->background.size[0] = b->background.area[0] = width;
  b->background.area[1] = h;
  b->background.size[1] = repeat ? 37 : h;
  b->background.repeat[1] = repeat;
  for (int i = 0; i < 4; i++) {
    b->radius[2 * i] = b->radius[2 * i + 1] = radius;
    b->width[i] = side ? 2 : 0;
    b->style[i] = side;
    b->color[i] = 0x88774411;
  }
  if (inset) {
    b->inset.count = 1;
    b->inset.layers[0] = (BoxShadow){2, 4, 8, 1, 0x99000000, 1};
  }
  memset(image, 0x5a, sizeof image);
  memset(reference, 0x5a, sizeof reference);
  for (int y = 0; y < h; y++) {
    assert(css_border_raster(&box, 0, y, width, 1, reference[y], stride, premultiply));
  }
  render(&box, premultiply);
  assert(!memcmp(image, reference, sizeof image));
  unsigned hash = 2166136261u;
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < width; x++) {
      hash = (hash ^ image[y][x]) * 16777619u;
    }
  }
  clock_t start = clock();
  for (int i = 0; i < 4; i++) {
    render(&box, premultiply);
  }
  printf("%s %08x %.3f ms\n", name, hash, 1000.0 * (clock() - start) / CLOCKS_PER_SEC);
}

int main(void) {
  const char *bar = "linear-gradient(to right,#18579080,#59cbad 63%,#e3a117)";
  run("banner", bar, 768, 240, 0, 0, 0, 0, 1);
  run("card", bar, 360, 180, 12, CSS_BORDER_SOLID, 0, 0, 1);
  run("strip", "repeating-linear-gradient(to left,red 0%,blue 20%)", 640, 96, 4,
      CSS_BORDER_DOUBLE, 2, 0, 0);
  run("dashed", bar, 180, 80, 9, CSS_BORDER_DASHED, 0, 0, 0);
  run("inset", bar, 180, 80, 9, CSS_BORDER_SOLID, 0, 1, 1);
  run("no-repeat", bar, 180, 80, 9, 0, 1, 0, 1);
  run("space", bar, 180, 80, 9, 0, 3, 0, 1);
  run("diagonal", "linear-gradient(45deg,red,blue)", 180, 80, 9, 0, 0, 0, 1);
  return 0;
}
