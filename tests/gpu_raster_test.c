/* The CPU compositor against the GPU renderer, pixel for pixel. Every scene that
 * gpu_scene_test.c draws whole is drawn again by raster.c and compared with what
 * the GPU drew (gpu_renderer_draw and gpu_renderer_viewport are wrapped for that).
 * Then come scenes that test lacks: the text kinds with their gamma, a long list at
 * 125 %, and partial redraws, which must leave what a whole redraw leaves. The list
 * is captured again with its masks in their own images, as the Windows host's CPU
 * renderer takes them: the same pixels to a step of rounding.
 * Build: gpu_scene_test.c's sources plus src/platform/gpu/raster.c and
 * -Wl,--wrap,gpu_renderer_draw -Wl,--wrap,gpu_renderer_viewport
 * -Wl,--wrap,gpu_renderer_destroy. */
#define main gpu_scene_main
#include "gpu_scene_test.c"
#undef main
#include "platform/gpu/raster.h"

/* A channel may differ by this much where the two round or filter differently, and
 * one pixel in RARE by more: where a corner meets the GPU's 2 x 2 derivatives in a
 * way the CPU's emulation of them misses. */
enum { TOLERANCE = 3, RARE = 2000 };

static int compared, mismatched;

typedef struct {
  const GpuRenderer *renderer;
  int w, h;
} Viewport;

static Viewport viewports[16];

void __real_gpu_renderer_viewport(GpuRenderer *, int, int);
void __real_gpu_renderer_destroy(GpuRenderer *);
int __real_gpu_renderer_draw(GpuRenderer *, const GpuScene *, unsigned, int);

void __wrap_gpu_renderer_viewport(GpuRenderer *r, int w, int h) {
  __real_gpu_renderer_viewport(r, w, h);
  for (int i = 0; i < 16; i++) {
    if (viewports[i].renderer == r || !viewports[i].renderer) {
      viewports[i] = (Viewport){r, w, h};
      return;
    }
  }
}

/* Viewports are found by renderer address, and a renderer made after this one is
 * destroyed may get the same address: it must not inherit this one's size. */
void __wrap_gpu_renderer_destroy(GpuRenderer *r) {
  for (int i = 0; i < 16; i++) {
    if (viewports[i].renderer == r) {
      viewports[i].w = viewports[i].h = 0;
    }
  }
  __real_gpu_renderer_destroy(r);
}

static void output_size(const GpuRenderer *r, const GpuScene *s, int *w, int *h) {
  *w = *h = 0;
  for (int i = 0; i < 16 && viewports[i].renderer; i++) {
    if (viewports[i].renderer == r) {
      *w = viewports[i].w;
      *h = viewports[i].h;
    }
  }
  int sized = s->capture.output_width > 0 && s->capture.output_height > 0;
  if (!*w) {
    *w = sized ? s->capture.output_width : s->width;
    *h = sized ? s->capture.output_height : s->height;
  }
}

/* Compares the GPU's frame, W x H at the bottom left of the surface, with the CPU's.
 * Returns the number of pixels that differ by more than TOLERANCE. */
static long compare(const char *what, const uint32_t *cpu, int w, int h, int strict) {
  unsigned char *gl = malloc((size_t)w * h * 4);
  assert(gl);
  glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, gl);
  long off = 0;
  int worst = 0, wx = 0, wy = 0;
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      const unsigned char *g = gl + ((size_t)(h - 1 - y) * w + x) * 4;
      uint32_t p = cpu[(size_t)y * w + x];
      int d[4] = {abs(g[0] - (int)(p >> 16 & 255)), abs(g[1] - (int)(p >> 8 & 255)),
                  abs(g[2] - (int)(p & 255)), abs(g[3] - (int)(p >> 24))};
      int m = d[0] > d[1] ? d[0] : d[1];
      m = m > d[2] ? m : d[2];
      m = m > d[3] ? m : d[3];
      off += m > TOLERANCE;
      if (m > worst) {
        worst = m, wx = x, wy = y;
      }
    }
  }
  compared++;
  if (off && getenv("RASTER_DUMP")) {
    /* GPU, CPU and their difference times eight, side by side. */
    char name[64];
    snprintf(name, sizeof name, "raster-%02d.ppm", compared);
    FILE *f = fopen(name, "wb");
    assert(f);
    fprintf(f, "P6 %d %d 255\n", w * 3, h);
    for (int y = 0; y < h; y++) {
      for (int part = 0; part < 3; part++) {
        for (int x = 0; x < w; x++) {
          const unsigned char *g = gl + ((size_t)(h - 1 - y) * w + x) * 4;
          uint32_t p = cpu[(size_t)y * w + x];
          int c[3] = {p >> 16 & 255, p >> 8 & 255, p & 255};
          for (int k = 0; k < 3; k++) {
            int v = part == 0 ? g[k] : part == 1 ? c[k] : abs(g[k] - c[k]) * 8;
            fputc(v > 255 ? 255 : v, f);
          }
        }
      }
    }
    fclose(f);
  }
  if (off || getenv("RASTER_VERBOSE")) {
    const unsigned char *g = gl + ((size_t)(h - 1 - wy) * w + wx) * 4;
    uint32_t p = cpu[(size_t)wy * w + wx];
    fprintf(off * RARE > (long)w * h && strict ? stderr : stdout,
            "raster %s %dx%d: %ld pixels off by more than %d, worst %d at %d,%d "
            "(gpu %u %u %u %u, cpu %u %u %u %u)\n",
            what, w, h, off, TOLERANCE, worst, wx, wy, g[0], g[1], g[2], g[3],
            p >> 16 & 255, p >> 8 & 255, p & 255, p >> 24);
  }
  free(gl);
  if (off * RARE > (long)w * h && strict) {
    mismatched++;
  }
  return off;
}

int __wrap_gpu_renderer_draw(GpuRenderer *r, const GpuScene *s, unsigned fbo,
                             int force) {
  int result = __real_gpu_renderer_draw(r, s, fbo, force);
  int rect[4];
  /* Partial GPU frames hold what earlier scenes left; the CPU's are tested below. */
  if (result != 1 || fbo || gpu_renderer_damage(r, rect)) {
    return result;
  }
  for (size_t i = 0; i < s->batch_count; i++) {
    if (s->batches[i].kind == GPU_THREE) {
      return result; /* the CPU draws no Three views */
    }
  }
  for (size_t i = 0; i < s->texture_count; i++) {
    const GpuImage *image = s->textures[i].image;
    if (image && image->renewable && !image->pixels) {
      return result; /* a renewable image, whose pixels the upload gave away */
    }
  }
  int w, h;
  output_size(r, s, &w, &h);
  char error[128];
  GpuRaster *raster = gpu_raster_create(error, sizeof error);
  assert(raster);
  gpu_raster_viewport(raster, w, h);
  if (gpu_raster_draw(raster, s, 1) != 1) {
    fprintf(stderr, "raster: %s\n", gpu_raster_error(raster));
    abort();
  }
  int fw, fh;
  const uint32_t *pixels = gpu_raster_pixels(raster, &fw, &fh);
  assert(pixels && fw == w && fh == h);
  compare("gpu_scene_test", pixels, w, h, 1);
  gpu_raster_destroy(raster);
  return result;
}

/* ---- Scenes of our own ------------------------------------------------------------
 */

#define SCALE 1.25f

enum { MASKS = 24, MASK_W = 150, MASK_H = 20 };

static GpuImage *gray[MASKS], *stripes[MASKS], *alpha_masks[MASKS];
static App *list;
static int list_kind, own_masks;

/* Line masks like DirectWrite's: stems of full and partial coverage, unequal stripes
 * for the subpixel kind. Placed on whole device pixels, as the Windows host does. */
static void make_masks(void) {
  static unsigned char one[MASK_W * MASK_H], four[MASK_W * MASK_H * 4],
      sub[MASK_W * MASK_H * 4];
  for (int m = 0; m < MASKS; m++) {
    for (int y = 0; y < MASK_H; y++) {
      for (int x = 0; x < MASK_W; x++) {
        int stem = (x * 7 + m * 13) % 11 < 3 && y > 3 && y < 16;
        int c = stem ? ((x + y + m) % 3 ? 255 : 96 + m) : (x + y) % 17 == 0 ? 40 : 0;
        size_t i = (size_t)y * MASK_W + x;
        one[i] = (unsigned char)c;
        four[i * 4] = four[i * 4 + 1] = four[i * 4 + 2] = four[i * 4 + 3] =
            (unsigned char)c;
        sub[i * 4] = (unsigned char)(c * (x % 3 == 0 ? 1 : .6f));
        sub[i * 4 + 1] = (unsigned char)c;
        sub[i * 4 + 2] = (unsigned char)(c * (x % 3 == 2 ? 1 : .7f));
        sub[i * 4 + 3] = sub[i * 4 + 1];
      }
    }
    alpha_masks[m] =
        gpu_image_create(&(GpuPixels){one, MASK_W, MASK_H, MASK_W, GPU_MASK});
    gray[m] =
        gpu_image_create(&(GpuPixels){four, MASK_W, MASK_H, MASK_W * 4, GPU_TEXT_GRAY});
    stripes[m] = gpu_image_create(
        &(GpuPixels){sub, MASK_W, MASK_H, MASK_W * 4, GPU_TEXT_SUBPIXEL});
  }
}

static int list_text(void *u, GpuBuilder *b, const AppText *t) {
  (void)u;
  float x = t->x, y = t->y, w = MASK_W / SCALE, h = MASK_H / SCALE;
  gpu_builder_align(b, &x, &y);
  int m = t->font % MASKS;
  if (list_kind == 0) {
    return gpu_builder_glyph_image(b, alpha_masks[m], x, y, w, h, t->color, 0, 0, 1, 1);
  }
  int kind = gpu_builder_text_kind(b);
  GpuImage *mask = kind == GPU_TEXT_SUBPIXEL && list_kind == 2 ? stripes[m] : gray[m];
  return gpu_builder_text_image(b, mask, x, y, w, h, t->color, (float)(m % 5), 0, 0, 1,
                                1);
}

static void list_rect(int x, int y, int w, int h, int radius, int border,
                      unsigned long color, unsigned long edge, int clipped) {
  int n = list->nrect++;
  list->rect[n] = (AppRect){.x = x,
                            .y = y,
                            .w = w,
                            .h = h,
                            .radius = radius,
                            .border = border,
                            .color = color,
                            .border_color = edge};
  list->paint[list->npaint++] = (AppPaint){
      .kind = PaintRect, .index = n, .clipped = clipped, .clip = {0, 36, 400, 264}};
}

static void list_label(int x, int y, int font, unsigned long color, int clipped) {
  int n = list->ntext++;
  list->text[n] =
      (AppText){.text = "row", .x = x, .y = y, .font = font, .color = color};
  list->paint[list->npaint++] = (AppPaint){
      .kind = PaintText, .index = n, .clipped = clipped, .clip = {0, 36, 400, 264}};
}

/* A header, rows of cards with a border, a badge and three text columns, a faded
 * and a turned card, and a scrollbar: 400 x 300 layout units at 125 %. */
static GpuScene *card_list_scene(int offset, const float *gamma) {
  memset(list, 0, sizeof *list);
  list->w = 400;
  list->h = 300;
  list->bg = 0xffffff;
  list_rect(0, 0, 400, 36, 0, 0, 0x20242c, 0, 0);
  list_label(16, 8, 7, 0xffffff, 0);
  for (int k = offset / 24; k < offset / 24 + 12; k++) {
    int y = 40 + k * 24 - offset;
    list_rect(8, y, 384, 22, 4, 1, k & 1 ? 0xf4f6fa : 0xffffff, 0xd0d5dd, 1);
    list_rect(336, y + 3, 44, 16, 8, 0, 0x3a7bd5, 0, 1);
    for (int c = 0; c < 3; c++) {
      list_label(20 + c * 104, y + 4, k * 3 + c, c == 1 ? 0x2060c0 : 0x1c1e21, 1);
    }
  }
  list->paint[list->npaint++] = (AppPaint){.kind = PaintOpacityBegin, .index = 40000};
  list_rect(40, 200, 120, 40, 10, 2, 0xffe0a0, 0x806020, 0);
  list_label(50, 210, 3, 0x402000, 0);
  list->paint[list->npaint++] = (AppPaint){.kind = PaintOpacityEnd};
  AppPaint *turn = &list->paint[list->npaint++];
  *turn = (AppPaint){.kind = PaintTransformBegin, .index = 1};
  float c = cosf(.3f), s = sinf(.3f), m[6] = {c, s, -s, c, 260, 210};
  memcpy(turn->transform, m, sizeof m);
  list_rect(-50, -15, 100, 30, 8, 1, 0xd0f0d0, 0x308030, 0);
  list_label(-40, -8, 5, 0x103010, 0);
  list->paint[list->npaint++] = (AppPaint){.kind = PaintTransformEnd, .index = 1};
  list_rect(392, 40 + offset % 200, 6, 60, 3, 0, 0x9aa0a6, 0, 0);
  GpuCapture capture = {.text = list_text,
                        .scale = SCALE,
                        .output_width = 500,
                        .output_height = 375,
                        .own_masks = own_masks};
  if (gamma) {
    memcpy(capture.text_gamma, gamma, sizeof capture.text_gamma);
  }
  char error[256];
  GpuScene *scene = gpu_scene_capture(list, &capture, error, sizeof error);
  if (!scene) {
    fprintf(stderr, "list capture: %s\n", error);
    abort();
  }
  return scene;
}

/* Whether two CPU frames of N pixels differ by at most one step in any channel: where
 * the turned card samples between texels, page and mask coordinates round apart. */
static int alike(const uint32_t *a, const uint32_t *b, size_t n) {
  for (size_t i = 0; i < n; i++) {
    for (int k = 0; k < 32; k += 8) {
      if (abs((int)(a[i] >> k & 255) - (int)(b[i] >> k & 255)) > 1) {
        return 0;
      }
    }
  }
  return 1;
}

static GpuScene *own_masks_scene(int offset, const float *gamma) {
  own_masks = 1;
  GpuScene *s = card_list_scene(offset, gamma);
  own_masks = 0;
  for (size_t i = 0; i < s->texture_count; i++) {
    assert(!s->textures[i].glyph_page);
  }
  return s;
}

static void card_list_test(GpuRenderer *renderer) {
  /* Factors of the kind DirectWrite's gamma 1.8 gives (dwrite_helpers.hlsl). */
  static const float gamma[4] = {.1494f, -.1166f, -.0337f, .0322f};
  char error[128];
  GpuRaster *raster = gpu_raster_create(error, sizeof error);
  assert(raster);
  GpuRaster *own = gpu_raster_create(error, sizeof error);
  assert(own);
  gpu_raster_viewport(own, 500, 375);
  static const char *names[] = {"list masks", "list gray text", "list subpixel text"},
                    *owned[] = {"list own masks", "list own gray text",
                                "list own subpixel text"};
  for (list_kind = 0; list_kind < 3; list_kind++) {
    GpuScene *s = card_list_scene(100, list_kind ? gamma : NULL);
    gpu_renderer_viewport(renderer, 500, 375);
    gpu_raster_viewport(raster, 500, 375);
    assert(__real_gpu_renderer_draw(renderer, s, 0, 1) == 1);
    assert(gpu_raster_draw(raster, s, 1) == 1);
    int w, h;
    const uint32_t *paged = gpu_raster_pixels(raster, &w, &h);
    compare(names[list_kind], paged, 500, 375, 1);
    /* The GPU's frame of the paged scene against the CPU's of the masks. */
    GpuScene *t = own_masks_scene(100, list_kind ? gamma : NULL);
    assert(gpu_raster_draw(own, t, 1) == 1);
    const uint32_t *loose = gpu_raster_pixels(own, &w, &h);
    compare(owned[list_kind], loose, 500, 375, 1);
    assert(alike(paged, loose, (size_t)w * h));
    gpu_scene_destroy(t);
    gpu_scene_destroy(s);
  }
  /* Scrolling: each frame redraws what changed, onto what the last one left. It
   * must leave the same pixels as a whole redraw. */
  GpuRaster *whole = gpu_raster_create(error, sizeof error);
  assert(whole);
  gpu_raster_viewport(whole, 500, 375);
  list_kind = 2;
  int partial = 0;
  for (int step = 0; step < 6; step++) {
    GpuScene *s = card_list_scene(107 + step * 7, gamma);
    assert(gpu_raster_draw(raster, s, 0) == 1);
    int rect[4];
    partial += gpu_raster_damage(raster, rect);
    assert(gpu_raster_draw(whole, s, 1) == 1);
    int w, h;
    const uint32_t *a = gpu_raster_pixels(raster, &w, &h),
                   *b = gpu_raster_pixels(whole, &w, &h);
    assert(!memcmp(a, b, (size_t)w * h * 4));
    gpu_scene_destroy(s);
  }
  assert(partial == 6);
  /* The same with masks in their own images: their damage keys hold as well. */
  for (int step = 0; step < 6; step++) {
    GpuScene *s = own_masks_scene(107 + step * 7, gamma);
    assert(gpu_raster_draw(own, s, 0) == 1);
    int rect[4];
    partial += gpu_raster_damage(own, rect);
    assert(gpu_raster_draw(whole, s, 1) == 1);
    int w, h;
    const uint32_t *a = gpu_raster_pixels(own, &w, &h),
                   *b = gpu_raster_pixels(whole, &w, &h);
    assert(!memcmp(a, b, (size_t)w * h * 4));
    gpu_scene_destroy(s);
  }
  assert(partial == 12);
  /* The same scene again draws nothing. */
  GpuScene *s = card_list_scene(135, gamma);
  assert(gpu_raster_draw(raster, s, 0) == 1);
  assert(gpu_raster_draw(raster, s, 0) == 0);
  /* An idle window releases its frame. The same scene then draws whole, as an
   * expose needs, and the next one in part again, onto what that left. */
  gpu_raster_release(raster);
  int w, h, rect[4];
  assert(!gpu_raster_pixels(raster, &w, &h));
  gpu_raster_release(raster);
  assert(!gpu_raster_damage(raster, rect));
  assert(gpu_raster_draw(raster, s, 0) == 1 && !gpu_raster_damage(raster, rect));
  for (int step = 0; step < 2; step++) {
    if (step) {
      gpu_scene_destroy(s);
      s = card_list_scene(142, gamma);
      assert(gpu_raster_draw(raster, s, 0) == 1 && gpu_raster_damage(raster, rect));
    }
    assert(gpu_raster_draw(whole, s, 1) == 1);
    const uint32_t *a = gpu_raster_pixels(raster, &w, &h),
                   *b = gpu_raster_pixels(whole, &w, &h);
    assert(a && !memcmp(a, b, (size_t)w * h * 4));
  }
  gpu_scene_destroy(s);
  gpu_raster_destroy(own);
  gpu_raster_destroy(whole);
  gpu_raster_destroy(raster);
}

/* Bars of several colors below one square for each of the COUNT effects. */
static GpuScene *effects_scene(const AppEffect *effects, int count, int shift) {
  static const unsigned long colors[] = {0x1976d2, 0xffe0b0, 0x202020, 0x8bc34a};
  memset(list, 0, sizeof *list);
  list->w = 400;
  list->h = 300;
  list->bg = 0xffffff;
  for (int i = 0; i < 24; i++) {
    list_rect(0, i * 12 + shift, 400, 12, 0, 0, colors[i % 4], 0, 0);
  }
  for (int i = 0; i < count; i++) {
    int x = 10 + i % 6 * 64, y = 10 + i / 6 * 64;
    list->paint[list->npaint++] = (AppPaint){.kind = PaintOpacityBegin,
                                             .index = i % 3 ? 65535 : 40000,
                                             .effect = &effects[i]};
    list_rect(x, y, 30, 40, 6, 0, 0xd32f2f, 0, 0);
    list_rect(x + 14, y + 8, 30, 24, 0, 0, 0x40c080, 0, 0);
    list->paint[list->npaint++] = (AppPaint){.kind = PaintOpacityEnd};
  }
  GpuCapture capture = {
      .text = list_text, .scale = SCALE, .output_width = 500, .output_height = 375};
  char error[256];
  GpuScene *scene = gpu_scene_capture(list, &capture, error, sizeof error);
  assert(scene);
  return scene;
}

static void effects_test(GpuRenderer *renderer) {
  AppEffect exact[BLEND_PLUS_LIGHTER + 1] = {{EFFECT_COLORS,
                                              {.4f, .3f, .2f, 0, .1f, .1f, .6f, .1f, 0,
                                               0, 0, .2f, .9f, 0, -.1f, 0, 0, 0, .7f}}};
  for (int i = 1; i <= BLEND_PLUS_LIGHTER; i++) {
    exact[i] = (AppEffect){EFFECT_BLEND, {(float)i}};
  }
  static const AppEffect soft[] = {{EFFECT_BLUR, {1}},
                                   {EFFECT_BLUR, {4}},
                                   {EFFECT_BLUR, {7.5f}},
                                   {EFFECT_SHADOW, {6, 9, 0, 0, 0, 0, 1}},
                                   {EFFECT_SHADOW, {-4, 6, 3, .8f, .2f, .1f, .7f}}};
  char error[128];
  int w, h;
  GpuRaster *raster = gpu_raster_create(error, sizeof error),
            *whole = gpu_raster_create(error, sizeof error);
  assert(raster && whole);
  gpu_renderer_viewport(renderer, 500, 375);
  gpu_raster_viewport(raster, 500, 375);
  gpu_raster_viewport(whole, 500, 375);
  GpuScene *s = effects_scene(exact, BLEND_PLUS_LIGHTER + 1, 0);
  assert(__real_gpu_renderer_draw(renderer, s, 0, 1) == 1);
  assert(gpu_raster_draw(raster, s, 1) == 1);
  compare("colors and blending", gpu_raster_pixels(raster, &w, &h), 500, 375, 1);
  gpu_scene_destroy(s);
  /* What changes below a blended layer changes the layer. */
  for (int step = 1; step < 4; step++) {
    s = effects_scene(exact, BLEND_PLUS_LIGHTER + 1, step);
    assert(gpu_raster_draw(raster, s, 0) == 1 && gpu_raster_draw(whole, s, 1) == 1);
    assert(!memcmp(gpu_raster_pixels(raster, &w, &h), gpu_raster_pixels(whole, &w, &h),
                   (size_t)w * h * 4));
    gpu_scene_destroy(s);
  }
  /* The GPU looks up fewer places than the CPU to blur. */
  s = effects_scene(soft, 5, 0);
  assert(__real_gpu_renderer_draw(renderer, s, 0, 1) == 1);
  assert(gpu_raster_draw(raster, s, 1) == 1);
  const uint32_t *cpu = gpu_raster_pixels(raster, &w, &h);
  unsigned char *gl = malloc((size_t)w * h * 4);
  assert(gl);
  glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, gl);
  long off = 0;
  for (int i = 0; i < w * h; i++) {
    const unsigned char *g = gl + ((size_t)(h - 1 - i / w) * w + i % w) * 4;
    int far = abs(g[0] - (int)(cpu[i] >> 16 & 255)) > 12 ||
              abs(g[1] - (int)(cpu[i] >> 8 & 255)) > 12 ||
              abs(g[2] - (int)(cpu[i] & 255)) > 12;
    off += far;
  }
  printf("effects: %ld pixels of blurs and shadows off by more than 12\n", off);
  assert(off < 200);
  free(gl);
  gpu_scene_destroy(s);
  gpu_raster_destroy(raster);
  gpu_raster_destroy(whole);
}

/* ---- CSS boxes with an even border ---- */

typedef struct {
  int x, y, w, h;
  float radius, line;
  unsigned long fill;
  uint32_t edge;
} EvenBox;

/* Cards, a square, a thick border, one without a fill, translucent borders and a
 * translucent fill. */
static const EvenBox even_boxes[] = {
    {8, 6, 100, 44, 8, 1, 0xffffff, 0xffe3e6ea},
    {116, 8, 60, 24, 10, 1, 0x3a7bd5, 0xff1d4ed8},
    {186, 6, 56, 36, 0, 2, 0xfafafa, 0xff202020},
    {8, 60, 80, 56, 16, 3, 0x202430, 0xff8090a0},
    {96, 58, 40, 30, 6, 1, STYLE_TRANSPARENT, 0xff2563eb},
    {144, 60, 56, 36, 10, 2, 0xffffff, 0x802563eb},
    {206, 60, 40, 40, 14, 1, 0x813a7bd5, 0x80d03030},
    {10, 124, 230, 70, 8, 1, 0xffffff, 0xffe3e6ea}};

enum { EVEN_BOXES = sizeof even_boxes / sizeof *even_boxes };

static void even_paint(CssBorderPaint *p, const EvenBox *e) {
  *p = (CssBorderPaint){.active = 1};
  for (int i = 0; i < 4; i++) {
    p->radius[2 * i] = p->radius[2 * i + 1] = e->radius;
    p->shape[i] = 1;
    p->width[i] = e->line;
    p->style[i] = CSS_BORDER_SOLID;
    p->color[i] = e->edge;
  }
}

/* Stripes of four colors under the boxes, so that what a box lets through shows. */
static GpuScene *even_scene(float scale, int boxes) {
  static const unsigned long colors[] = {0xf0f2f5, 0x1976d2, 0xffe0b0, 0x303030};
  memset(list, 0, sizeof *list);
  list->w = 250;
  list->h = 200;
  list->bg = 0xf0f2f5;
  for (int i = 0; i < 20; i++) {
    list_rect(0, i * 10, 250, 10, 0, 0, colors[i % 4], 0, 0);
  }
  for (int i = 0; boxes && i < EVEN_BOXES; i++) {
    const EvenBox *e = &even_boxes[i];
    list_rect(e->x, e->y, e->w, e->h, 0, 0, e->fill, 0, 0);
    even_paint(&list->rect[list->nrect - 1].css_box, e);
  }
  GpuCapture capture = {.text = list_text,
                        .scale = scale,
                        .output_width = (int)ceilf(250 * scale),
                        .output_height = (int)ceilf(200 * scale)};
  char error[256];
  GpuScene *scene = gpu_scene_capture(list, &capture, error, sizeof error);
  assert(scene);
  return scene;
}

/* A box whose border has neither dots nor dashes is drawn in nine parts: corners and
 * edges from the picture of a small box of that border, and its fill. Its pixels are
 * those of the whole picture of css_border_raster(), laid on the same stripes, to a
 * step of rounding, at every scale; one small picture serves each kind of border. The
 * GPU draws what the CPU does. */
static void even_border_test(GpuRenderer *renderer) {
  static const float scales[] = {1, 1.25f, 1.5f, 1.75f, 2};
  char error[128];
  GpuRaster *raster = gpu_raster_create(error, sizeof error),
            *page = gpu_raster_create(error, sizeof error);
  assert(raster && page);
  int worst = 0, at = 0;
  long stepped = 0;
  uint32_t seen[2] = {0};
  float where = 0;
  for (size_t n = 0; n < sizeof scales / sizeof *scales; n++) {
    float scale = scales[n];
    GpuScene *s = even_scene(scale, 1), *under = even_scene(scale, 0);
    assert(s->texture_count <= EVEN_BOXES);
    for (size_t i = 0; i < s->texture_count; i++) {
      const GpuImage *part = s->textures[i].image;
      assert(part->width == part->height && part->width <= 2 * 16 * scale + 1);
    }
    int w = s->capture.output_width, h = s->capture.output_height, fw, fh;
    gpu_raster_viewport(raster, w, h);
    gpu_raster_viewport(page, w, h);
    gpu_renderer_viewport(renderer, w, h);
    assert(gpu_raster_draw(raster, s, 1) == 1 && gpu_raster_draw(page, under, 1) == 1);
    assert(__real_gpu_renderer_draw(renderer, s, 0, 1) == 1);
    const uint32_t *cpu = gpu_raster_pixels(raster, &fw, &fh);
    compare("even borders", cpu, w, h, 1);
    uint32_t *want = malloc((size_t)w * h * 4);
    assert(want);
    memcpy(want, gpu_raster_pixels(page, &fw, &fh), (size_t)w * h * 4);
    for (int i = 0; i < EVEN_BOXES; i++) {
      const EvenBox *e = &even_boxes[i];
      int x0 = (int)roundf(e->x * scale), y0 = (int)roundf(e->y * scale);
      int pw = (int)roundf((e->x + e->w) * scale) - x0,
          ph = (int)roundf((e->y + e->h) * scale) - y0;
      AppRect r = {.w = pw, .h = ph, .color = e->fill};
      even_paint(&r.css_box, e);
      CssGradient none = {0};
      css_border_scale(&r.css_box, &none, scale);
      uint32_t *box = malloc((size_t)pw * ph * 4);
      assert(box && css_border_raster(&r, 0, 0, pw, ph, box, pw, 1));
      for (int y = 0; y < ph; y++) {
        for (int x = 0; x < pw; x++) {
          uint32_t p = box[y * pw + x], *d = &want[(y0 + y) * w + x0 + x], out = 0;
          float rest = 1 - (p >> 24) / 255.f;
          for (int k = 0; k < 32; k += 8) {
            float v = (p >> k & 255) / 255.f + (*d >> k & 255) / 255.f * rest;
            out |= (uint32_t)(v >= 1 ? 255 : (int)(v * 255 + .5f)) << k;
          }
          *d = out;
        }
      }
      free(box);
    }
    for (int i = 0; i < w * h; i++) {
      int off = 0;
      for (int k = 0; k < 32; k += 8) {
        int d = abs((int)(cpu[i] >> k & 255) - (int)(want[i] >> k & 255));
        off = d > off ? d : off;
      }
      stepped += off > 0;
      if (off > worst) {
        worst = off, at = i, where = scale, seen[0] = cpu[i], seen[1] = want[i];
      }
    }
    free(want);
    gpu_scene_destroy(s);
    gpu_scene_destroy(under);
  }
  printf(
      "even borders: %ld pixels a step off the whole picture, worst %d (at %g: pixel "
      "%d, parts %08x, picture %08x)\n",
      stepped, worst, where, at, seen[0], seen[1]);
  fflush(stdout);
  assert(worst <= 1);
  /* Dashes keep the whole picture. */
  gpu_scene_destroy(even_scene(1.25f, 1));
  list->rect[list->nrect - 1].css_box.style[2] = CSS_BORDER_DASHED;
  GpuCapture capture = {.text = list_text, .scale = 1.25f};
  GpuScene *s = gpu_scene_capture(list, &capture, error, sizeof error);
  int whole = 0;
  for (size_t i = 0; s && i < s->texture_count; i++) {
    whole += s->textures[i].image->width > 200;
  }
  assert(s && whole == 1);
  gpu_scene_destroy(s);
  gpu_raster_destroy(page);
  gpu_raster_destroy(raster);
}

/* A phone's page is a whole number of units wide and high, so the two scales differ a
 * little, and the parts of a box meet off the display's pixels. The fill has no
 * smoothed edges there: what is under the box would show as a line across it. Batches
 * with a rounded shape or a clip take the program that smooths; here all of them do. */
static void even_seam_test(GpuRenderer *renderer) {
  char error[128];
  GpuRaster *raster = gpu_raster_create(error, sizeof error);
  GpuScene *s = even_scene(2, 1);
  assert(raster && s);
  s->capture.output_width = s->capture.output_height = 0;
  for (size_t i = 0; i < s->batch_count; i++) {
    s->batches[i].simple = 0;
  }
  int w = 500, h = 399, fw, fh;
  gpu_raster_viewport(raster, w, h);
  gpu_renderer_viewport(renderer, w, h);
  assert(gpu_raster_draw(raster, s, 1) == 1);
  assert(__real_gpu_renderer_draw(renderer, s, 0, 1) == 1);
  const uint32_t *cpu = gpu_raster_pixels(raster, &fw, &fh);
  unsigned char *gl = malloc((size_t)w * h * 4);
  assert(gl);
  glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, gl);
  int cpu_off = 0, gl_off = 0;
  for (int i = 0; i < EVEN_BOXES; i++) {
    const EvenBox *e = &even_boxes[i];
    if (e->fill >> 24) {
      continue;
    }
    int in = 2 * (int)e->line + 1, x = 2 * e->x + e->w;
    for (int y = 2 * e->y + in; y < 2 * (e->y + e->h) - in; y++) {
      const unsigned char *g = gl + ((size_t)(h - 1 - y) * w + x) * 4;
      unsigned long there = (unsigned long)g[0] << 16 | g[1] << 8 | g[2];
      cpu_off += (cpu[y * w + x] & 0xffffff) != e->fill;
      gl_off += there != e->fill;
    }
  }
  printf("even seams: %d rows off on the CPU, %d on the GPU\n", cpu_off, gl_off);
  fflush(stdout);
  assert(!cpu_off && !gl_off);
  free(gl);
  gpu_scene_destroy(s);
  gpu_raster_destroy(raster);
}

int main(void) {
  list = calloc(1, sizeof *list);
  assert(list);
  make_masks();
  int status = gpu_scene_main();
  if (status) {
    return status;
  }
  /* gpu_scene_main closed its display: open one with the text kinds. */
  EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  assert(eglInitialize(display, NULL, NULL) && eglBindAPI(EGL_OPENGL_ES_API));
  EGLint attrs[] = {EGL_SURFACE_TYPE,
                    EGL_PBUFFER_BIT,
                    EGL_RENDERABLE_TYPE,
                    EGL_OPENGL_ES3_BIT,
                    EGL_RED_SIZE,
                    8,
                    EGL_GREEN_SIZE,
                    8,
                    EGL_BLUE_SIZE,
                    8,
                    EGL_ALPHA_SIZE,
                    8,
                    EGL_NONE};
  EGLConfig config;
  EGLint count;
  assert(eglChooseConfig(display, attrs, &config, 1, &count) && count);
  EGLint context_attrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE},
         surface_attrs[] = {EGL_WIDTH, 512, EGL_HEIGHT, 512, EGL_NONE};
  EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, context_attrs);
  EGLSurface surface = eglCreatePbufferSurface(display, config, surface_attrs);
  assert(eglMakeCurrent(display, surface, surface, context));
  char error[512];
  GpuRenderer *renderer =
      gpu_renderer_create(&(GpuRenderHost){.text_kinds = 1}, error, sizeof error);
  if (!renderer) {
    fprintf(stderr, "create: %s\n", error);
    abort();
  }
  card_list_test(renderer);
  effects_test(renderer);
  even_border_test(renderer);
  even_seam_test(renderer);
  gpu_renderer_destroy(renderer);
  eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroySurface(display, surface);
  eglDestroyContext(display, context);
  eglTerminate(display);
  for (int m = 0; m < MASKS; m++) {
    gpu_image_release(gray[m]);
    gpu_image_release(stripes[m]);
    gpu_image_release(alpha_masks[m]);
  }
  free(list);
  printf("gpu_raster_test: %d frames compared, %d with more than one pixel in %d off "
         "by more than %d\n",
         compared, mismatched, RARE, TOLERANCE);
  return mismatched != 0;
}
