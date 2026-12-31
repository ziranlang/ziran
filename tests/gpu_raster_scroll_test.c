/* The CPU compositor moves the last frame when a scroll only moved what it shows,
 * and draws just the strip it uncovers and what did not merely move. After every
 * step of a scripted scroll its frame must equal a whole redraw of the same scene.
 * The page has what a moved picture gets wrong first: a fixed header and badge over
 * the scrollport, a sticky title, a nested box with its own clip that scrolls with
 * the page, a selection that grows, a faded and a turned card, and a scrollbar,
 * at 100, 125 and 150 %. A moved quad may come out of float rounding one step of a
 * channel off a fresh draw at a pixel of an edge; a copy keeps that step as it is,
 * so a long scroll up and down must never get further off than that. No GPU or
 * display is needed.
 * Build: cc -std=gnu11 -O2 -Isrc tests/gpu_raster_scroll_test.c
 *   src/platform/gpu/raster.c src/platform/gpu/scene.c src/platform/gpu/pace.c
 *   src/ui/glide.c src/platform/gpu/three_snapshot.c src/ui/masks.c
 *   src/ui/css/border.c src/ui/css/gradient.c src/ui/css/background.c
 *   src/ui/css/numeric.c src/ui/css/syntax.c src/ui/css/color.c src/ui/scene3d.c
 *   src/ui/scene3d_layout.c src/ui/scene3d_geometry.c src/ui/scene3d_math.c
 *   src/ui/scene3d_color.c tests/windows/gpu_scene_host.c -lm */
#include "platform/gpu/internal.h"
#include "platform/gpu/raster.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { W = 400, H = 300, TOP = 36, BAR = 8, MASKS = 16, MASK_W = 120, MASK_H = 16 };

static App *page;
static float scale;
static GpuImage *masks[MASKS];

/* Line masks of full and partial coverage, as DirectWrite's gray text. */
static void make_masks(void) {
  static unsigned char four[MASK_W * MASK_H * 4];
  for (int m = 0; m < MASKS; m++) {
    for (int y = 0; y < MASK_H; y++) {
      for (int x = 0; x < MASK_W; x++) {
        int stem = (x * 5 + m * 11) % 9 < 3 && y > 2 && y < 13;
        int c = stem ? ((x + y + m) % 3 ? 255 : 90 + m) : (x + y) % 13 == 0 ? 50 : 0;
        memset(four + ((size_t)y * MASK_W + x) * 4, c, 4);
      }
    }
    masks[m] =
        gpu_image_create(&(GpuPixels){four, MASK_W, MASK_H, MASK_W * 4, GPU_TEXT_GRAY});
    assert(masks[m]);
  }
}

static int page_text(void *user, GpuBuilder *b, const AppText *t) {
  (void)user;
  float x = t->x, y = t->y;
  gpu_builder_align(b, &x, &y);
  return gpu_builder_text_image(b, masks[t->font % MASKS], x, y, MASK_W / scale,
                                MASK_H / scale, t->color, 0, 0, 0, 1, 1);
}

static const AppClip port = {0, TOP, W - BAR, H - TOP};

static void rect(int x, int y, int w, int h, int radius, int border,
                 unsigned long color, unsigned long edge, const AppClip *clip) {
  int n = page->nrect++;
  page->rect[n] = (AppRect){.x = x,
                            .y = y,
                            .w = w,
                            .h = h,
                            .radius = radius,
                            .border = border,
                            .color = color,
                            .border_color = edge};
  page->paint[page->npaint++] = (AppPaint){.kind = PaintRect,
                                           .index = n,
                                           .clipped = !!clip,
                                           .clip = clip ? *clip : (AppClip){0}};
}

static void label(int x, int y, int font, unsigned long color, const AppClip *clip) {
  int n = page->ntext++;
  page->text[n] =
      (AppText){.text = "row", .x = x, .y = y, .font = font, .color = color};
  page->paint[page->npaint++] = (AppPaint){.kind = PaintText,
                                           .index = n,
                                           .clipped = !!clip,
                                           .clip = clip ? *clip : (AppClip){0}};
}

static AppClip meet(AppClip a, AppClip b) {
  int x0 = a.x > b.x ? a.x : b.x, y0 = a.y > b.y ? a.y : b.y;
  int x1 = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w;
  int y1 = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;
  return (AppClip){x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0};
}

/* The page scrolled down by OFFSET units, with SELECTED rows selected. */
static GpuScene *page_scene(int offset, int selected, float at_scale) {
  memset(page, 0, sizeof *page);
  page->w = W;
  page->h = H;
  page->bg = 0xffffff;
  /* The scrollport's own background, one color over all of it. */
  rect(port.x, port.y, port.w, port.h, 0, 0, 0xf7f8fa, 0, &port);
  for (int k = 0; k < 40; k++) {
    int y = TOP + 4 + k * 26 - offset;
    if (y + 26 < TOP || y > H) {
      continue;
    }
    rect(8, y, 376, 24, 5, 1, k & 1 ? 0xeef1f6 : 0xffffff, 0xc8ced8, &port);
    rect(320, y + 4, 48, 16, 8, 0, 0x3a7bd5, 0, &port);
    for (int c = 0; c < 2; c++) {
      label(18 + c * 140, y + 5, k * 2 + c, c ? 0x2060c0 : 0x1c1e21, &port);
    }
    if (k >= 3 && k < 3 + selected) {
      /* A selection over the row's text, translucent like a highlight. */
      page->paint[page->npaint++] =
          (AppPaint){.kind = PaintOpacityBegin, .index = 26000};
      rect(16, y + 3, 260, 18, 0, 0, 0x3390ff, 0, &port);
      page->paint[page->npaint++] = (AppPaint){.kind = PaintOpacityEnd};
    }
  }
  /* A nested box that scrolls with the page and clips its own rows. */
  AppClip inner = meet((AppClip){24, TOP + 330 - offset, 220, 70}, port);
  rect(20, TOP + 326 - offset, 228, 78, 6, 1, 0xfffbe6, 0xd9b44a, &port);
  for (int k = 0; k < 6; k++) {
    rect(28, TOP + 320 + k * 18 - offset, 200, 16, 3, 0, k & 1 ? 0xffe9a8 : 0xfff3cc, 0,
         &inner);
    label(34, TOP + 320 + k * 18 - offset, 7 + k, 0x403000, &inner);
  }
  /* A faded card and a turned one inside the page. */
  page->paint[page->npaint++] = (AppPaint){.kind = PaintOpacityBegin, .index = 40000};
  rect(260, TOP + 420 - offset, 110, 40, 10, 2, 0xffe0a0, 0x806020, &port);
  page->paint[page->npaint++] = (AppPaint){.kind = PaintOpacityEnd};
  AppPaint *turn = &page->paint[page->npaint++];
  *turn = (AppPaint){.kind = PaintTransformBegin, .index = 1};
  float c = cosf(.25f), s = sinf(.25f),
        m[6] = {c, s, -s, c, 120, (float)(TOP + 520 - offset)};
  memcpy(turn->transform, m, sizeof m);
  rect(-50, -15, 100, 30, 8, 1, 0xd0f0d0, 0x308030, NULL);
  page->paint[page->npaint++] = (AppPaint){.kind = PaintTransformEnd, .index = 1};
  /* A title that sticks to the top of the scrollport once it reaches it. */
  int natural = TOP + 180 - offset, stuck = natural < TOP ? TOP : natural;
  rect(0, stuck, W - BAR, 22, 0, 0, 0x2d3748, 0, &port);
  label(12, stuck + 3, 3, 0xffffff, &port);
  /* The header and a badge stand on the window over the scrollport. */
  rect(0, 0, W, TOP, 0, 0, 0x20242c, 0, NULL);
  label(16, 10, 1, 0xffffff, NULL);
  rect(300, 250, 84, 28, 14, 0, 0x111111, 0, NULL);
  label(312, 256, 2, 0xffffff, NULL);
  /* The scrollbar's thumb, moving at its own rate. */
  rect(W - BAR + 1, TOP + 2 + offset * (H - TOP - 64) / 900, BAR - 2, 60, 3, 0,
       0x9aa0a6, 0, NULL);
  GpuCapture capture = {.text = page_text,
                        .scale = at_scale,
                        .output_width = (int)lroundf(W * at_scale),
                        .output_height = (int)lroundf(H * at_scale)};
  char error[256];
  GpuScene *scene = gpu_scene_capture(page, &capture, error, sizeof error);
  if (!scene) {
    fprintf(stderr, "capture: %s\n", error);
    abort();
  }
  return scene;
}

/* Steps of a wheel: small and large, down and up, some of whole device pixels at
 * every scale and some not, a jump past the scrollport, and a selection that grows. */
static const struct {
  int offset, selected;
} steps[] = {{0, 0},   {4, 0},   {12, 0},  {24, 1},  {40, 1},  {44, 2},  {47, 2},
             {56, 2},  {80, 2},  {120, 2}, {160, 3}, {176, 3}, {180, 3}, {200, 3},
             {196, 3}, {184, 3}, {140, 3}, {136, 3}, {400, 3}, {404, 3}, {420, 3},
             {460, 3}, {500, 3}, {496, 2}, {480, 2}, {320, 2}, {316, 2}, {300, 2},
             {8, 2},   {4, 2},   {0, 2},   {0, 0}};

/* Draws scene S with MOVING (incremental) and WHOLE (forced) and compares them.
 * Returns the largest channel difference; *OFF counts the pixels that differ. */
static int compare(GpuRaster *moving, GpuRaster *whole, const GpuScene *s, long *off) {
  assert(gpu_raster_draw(moving, s, 0) >= 0);
  assert(gpu_raster_draw(whole, s, 1) == 1);
  int w, h, w2, h2, worst = 0;
  const uint32_t *a = gpu_raster_pixels(moving, &w, &h),
                 *b = gpu_raster_pixels(whole, &w2, &h2);
  assert(a && b && w == w2 && h == h2);
  *off = 0;
  for (long p = 0; p < (long)w * h; p++) {
    if (a[p] != b[p]) {
      ++*off;
      for (int c = 0; c < 32; c += 8) {
        int d = abs((int)(a[p] >> c & 255) - (int)(b[p] >> c & 255));
        worst = d > worst ? d : worst;
      }
    }
  }
  return worst;
}

int main(void) {
  page = calloc(1, sizeof *page);
  assert(page);
  static const float scales[] = {1, 1.25f, 1.5f};
  int failures = 0;
  for (size_t k = 0; k < sizeof scales / sizeof *scales; k++) {
    scale = scales[k];
    make_masks();
    char error[128];
    GpuRaster *moving = gpu_raster_create(error, sizeof error),
              *whole = gpu_raster_create(error, sizeof error);
    assert(moving && whole);
    int shifted = 0;
    for (size_t i = 0; i < sizeof steps / sizeof *steps; i++) {
      GpuScene *s = page_scene(steps[i].offset, steps[i].selected, scale);
      long off;
      int worst = compare(moving, whole, s, &off);
      shifted += gpu_raster_shift(moving) != 0;
      if (worst > 1) {
        failures++;
        fprintf(stderr,
                "scale %.2f step %zu (offset %d, shift %d): %ld pixels differ from a "
                "whole redraw, by up to %d\n",
                scale, i, steps[i].offset, gpu_raster_shift(moving), off, worst);
      }
      assert(gpu_raster_draw(moving, s, 0) == 0);
      assert(gpu_raster_shift(moving) == 0);
      gpu_scene_destroy(s);
    }
    /* A long wheel ride down and up the page, in uneven steps. */
    unsigned seed = 12345;
    int offset = 0, direction = 1, worst_ever = 0;
    long most = 0;
    for (int i = 0; i < 200; i++) {
      seed = seed * 1103515245 + 12345;
      int step = (int)(seed >> 16) % 37 + 1;
      /* Reverse at the ends so the test keeps scrolling instead of counting
       * repeated stationary frames as opportunities to reuse pixels. */
      if (offset + direction * step < 0 || offset + direction * step > 700) {
        direction = -direction;
      }
      offset += direction * step;
      GpuScene *s = page_scene(offset, (i / 25) % 4, scale);
      long off;
      int worst = compare(moving, whole, s, &off);
      shifted += gpu_raster_shift(moving) != 0;
      worst_ever = worst > worst_ever ? worst : worst_ever;
      most = off > most ? off : most;
      gpu_scene_destroy(s);
    }
    printf("scale %.2f: long scroll off by at most %d, in at most %ld pixels\n", scale,
           worst_ever, most);
    if (worst_ever > 1 || most * 1000 > (long)(W * scale) * (long)(H * scale)) {
      fprintf(stderr, "scale %.2f: a long scroll drifted from whole redraws\n", scale);
      failures++;
    }
    printf("scale %.2f: %d of %zu steps moved the last frame\n", scale, shifted,
           sizeof steps / sizeof *steps + 200);
    /* Require real frame reuse even when fractional scales limit eligible moves. */
    if (shifted < 80) {
      fprintf(stderr, "scale %.2f: only %d steps moved the last frame\n", scale,
              shifted);
      failures++;
    }
    gpu_raster_destroy(moving);
    gpu_raster_destroy(whole);
    for (int m = 0; m < MASKS; m++) {
      gpu_image_release(masks[m]);
    }
  }
  free(page);
  printf("gpu_raster_scroll_test: %s\n", failures ? "FAILED" : "ok");
  return failures != 0;
}
