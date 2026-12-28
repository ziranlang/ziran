#include "platform/web/gpu.h"
#include "platform/web/gpu_capture.h"
#include "platform/gpu/internal.h"
#include "platform/gpu/pictures.h"
#include "platform/gpu/three_snapshot.h"
#include "bundle_internal.h"
#include "ui/scene3d_internal.h"
#include "ui/svg.h"
#include "../modules/three/surface.h"
#include <stdarg.h>
#include <stdio.h>
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static WebGpu *gpu;
static GpuImage *photo;
static char error[512];
static int three_draws, three_width;
static float scale = 1;
static int ready, real_draws, restored;
static int (*measure)(const AppImage *, int *, int *);
static Bundle *bundle;
static GpuThreeCache *frames;
static ThreeSurface *surface;

void bundle_fatal(const char *format, ...) {
  va_list args;
  va_start(args, format);
  vfprintf(stderr, format, args);
  va_end(args);
  fputc('\n', stderr);
  abort();
}

static int node(const char *tag, int parent) {
  int at = bundle->nnode++;
  Node *n = &bundle->node[at];
  n->scene3d = scene3d_create(tag);
  n->parent = parent;
  n->event = n->context_event = n->wheel_event = 0xffff;
  for (int i = 0; i < 6; i++) {
    n->pointer_event[i] = 0xffff;
  }
  if (parent >= 0) {
    Node *owner = &bundle->node[parent];
    owner->nkids++;
    bundle_link_children(bundle);
  }
  return at;
}

static const Scene3d *box(void) {
  if (!bundle) {
    bundle = calloc(1, sizeof *bundle);
    int root = node("threeCanvas", -1), mesh = node("mesh", root);
    int geometry = node("boxGeometry", mesh);
    for (int i = 0; i < 3; i++) {
      scene3d_argument_number(bundle->node[geometry].scene3d, i, 6);
    }
    int material = node("meshBasicMaterial", mesh);
    scene3d_text(bundle->node[material].scene3d, "color", "#ff0000");
    scene3d_numbers(bundle->node[material].scene3d, "fragmentBounds",
                    (double[]){.5, 0, 1.2, 1}, 4);
    scene3d_layout(bundle, root, 60, 30, 24, 24);
  }
  return &bundle->node[0].scene3d->scene;
}

static unsigned char *no_textures(const AppImage *image, int *w, int *h) {
  (void)image;
  (void)w;
  (void)h;
  return NULL;
}

static const unsigned char png[] = {
    137, 80,  78,  71, 13,  10, 26, 10, 0,  0,  0,   13,  73,  72,  68,
    82,  0,   0,   0,  2,   0,  0,  0,  2,  8,  6,   0,   0,   0,   114,
    182, 13,  36,  0,  0,   0,  17, 73, 68, 65, 84,  120, 156, 99,  248,
    207, 192, 240, 31, 132, 25, 96, 12, 0,  71, 202, 7,   249, 103, 89,
    110, 183, 0,   0,  0,   0,  73, 69, 78, 68, 174, 66,  96,  130};
static unsigned char raw[8 + 4 * 4];
static SvgPoint square[] = {{4, 0, 0}, {12, 0, 0}, {12, 12, 0}, {4, 12, 0}};
static SvgPath green = {square, 4, 0xff00ff00, 0, 0, 1, 0, 0, 0};
static SvgImage svg = {&green, 1};

double web_measure(const char *, double, const char *);
void web_font_metrics(const char *, float *);

int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *s) {
  (void)font;
  char css[128];
  web_gpu_font(css, sizeof css, "sans-serif", size, weight, italic);
  return (int)ceil(web_measure(css, spacing, s));
}

int platform_text_height(int font, float size, int weight, int italic) {
  (void)font;
  char css[128];
  web_gpu_font(css, sizeof css, "sans-serif", size, weight, italic);
  float measured[3];
  web_font_metrics(css, measured);
  return (int)ceilf(measured[0] + measured[1]);
}

static const char *family(void *u, int font);
static WebGpuCapture editing = {.family = family};

static int editor(void *u, GpuBuilder *b, const AppEditor *e) {
  (void)u;
  editing.scale = scale;
  return web_gpu_capture_editor(&editing, b, e);
}

static void changed(void *u, int measured) {
  (void)u;
  if (!measured) {
    ready++;
  }
}

static WebGpuCapture images = {.changed = changed};

static const char *family(void *u, int font) {
  (void)u;
  return font == 1 ? "sans-serif" : NULL;
}

static int text(void *u, GpuBuilder *b, const AppText *t) {
  (void)u;
  if (t->font == 1) {
    WebGpuCapture web = {.family = family, .scale = scale};
    return web_gpu_capture_text(&web, b, t);
  }
  unsigned char mask[64];
  memset(mask, 255, sizeof mask);
  GpuPixels p = {mask, 8, 8, 8, 1};
  return gpu_builder_glyph(b, &p, t->x, t->y, 0xffffff);
}

/* The view lays out pictures; this test draws them and asks for their sizes. */
void layout_image_measure_host(int (*host)(const AppImage *, int *, int *)) {
  measure = host;
}

static int image(void *u, GpuBuilder *b, const AppImage *im) {
  (void)u;
  if (im->bytes || im->svg) {
    images.scale = scale;
    web_gpu_images_open(&images);
    return web_gpu_capture_image(&images, b, im);
  }
  return gpu_builder_image(b, photo, im->x, im->y, im->w, im->h, 0, 0xffffffff, 0, 0, 1,
                           1);
}

static int token = 42;

static void *retain(void *u, const AppImage *im) {
  (void)u;
  if (im->scene3d != (const void *)1) {
    if (!frames) {
      frames = gpu_three_cache_create(no_textures);
    }
    return gpu_three_frame(frames, im->scene3d);
  }
  return &token;
}

static void release(void *u, void *p) {
  (void)u;
  if (p != &token) {
    gpu_three_frame_release(p);
  }
}

static int three(void *u, void *p, unsigned fbo, int w, int h) {
  (void)u;
  if (p != &token) {
    if (!surface) {
      surface = three_surface_create(gpu_three_snapshot_decode);
    }
    three_surface_draw_into(surface, gpu_three_frame_scene(p), fbo, w, h);
    real_draws++;
    return 1;
  }
  three_draws++;
  three_width = w;
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glViewport(0, 0, w, h);
  glClearColor(0, 1, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  return 1;
}

static int samples(void *u, void *p, unsigned fbo, int w, int h) {
  if (p == &token) {
    three(u, p, fbo, w, h);
    /* Color half a resolved row red. The row above it stays green. */
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, h - 2, w, 1);
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    return 1;
  }
  if (!surface) {
    surface = three_surface_create(gpu_three_snapshot_decode);
  }
  three_surface_draw_grid(surface, gpu_three_frame_scene(p), fbo, w, h);
  real_draws++;
  return 1;
}

static void rect(App *a, int x, int y, int w, int h, int radius, unsigned long color) {
  int n = a->nrect++;
  a->rect[n] =
      (AppRect){.x = x, .y = y, .w = w, .h = h, .radius = radius, .color = color};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintRect, .index = n};
}

static GpuScene *capture(void) {
  App *a = calloc(1, sizeof *a);
  if (!a) {
    return NULL;
  }
  a->w = a->h = 128;
  rect(a, 4, 4, 40, 40, 10, 0xff0000);
  a->ntext = 3;
  a->text[0] = (AppText){.text = "glyph", .x = 50, .y = 5};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintText};
  a->text[1] = (AppText){.text = "Ziran",
                         .x = 6,
                         .y = 100,
                         .size = 20,
                         .font = 1,
                         .weight = 70,
                         .color = 0xffffff,
                         .decoration = DECORATION_UNDERLINE,
                         .decoration_color = 0x00ff00};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintText, .index = 1};
  a->text[2] = (AppText){.text = "\360\237\230\200", /* a yellow face */
                         .x = 86,
                         .y = 104,
                         .size = 16,
                         .font = 1,
                         .color = 0x0000ff};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintText, .index = 2};
  a->nimage = 6;
  a->image[0] = (AppImage){.x = 70, .y = 5, .w = 8, .h = 8};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintImage};
  a->image[1] = (AppImage){.x = 100, .y = 4, .w = 12, .h = 14, .scene3d = (void *)1};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintImage, .index = 1};
  a->image[2] = (AppImage){.x = 112,
                           .y = 24,
                           .w = 12,
                           .h = 12,
                           .bytes = png,
                           .length = sizeof png,
                           .mime = "image/png"};
  a->image[3] = (AppImage){.x = 110, .y = 40, .w = 12, .h = 12, .svg = &svg};
  a->image[4] = (AppImage){.x = 112,
                           .y = 100,
                           .w = 12,
                           .h = 12,
                           .resource = 1,
                           .bytes = raw,
                           .length = sizeof raw,
                           .mime = "image/x-ziran-rgba"};
  a->image[5] = (AppImage){.x = 60, .y = 30, .w = 24, .h = 24, .scene3d = box()};
  for (int i = 2; i < 6; i++) {
    a->paint[a->npaint++] = (AppPaint){.kind = PaintImage, .index = i};
  }
  a->paint[a->npaint++] = (AppPaint){.kind = PaintOpacityBegin, .index = 32768};
  rect(a, 4, 60, 20, 20, 0, 0xff0000);
  rect(a, 14, 60, 20, 20, 0, 0xff0000);
  a->paint[a->npaint++] = (AppPaint){.kind = PaintOpacityEnd};
  rect(a, 90, 60, 30, 30, 0, 0xff0000);
  a->paint[a->npaint - 1].shape_count = 1;
  a->paint[a->npaint - 1].shape =
      (AppShape){.kind = APP_SHAPE_CIRCLE, .x = 90, .y = 60, .w = 20, .h = 20};
  rect(a, 50, 90, 20, 20, 4, 0xffffff);
  a->rect[a->nrect - 1].shadows = (BoxShadows){
      .count = 1, .layers = {{.x = 3, .y = 3, .blur = 4, .color = 0x800000ff}}};
  a->editor = (AppEditor){.visible = 1,
                          .x = 38,
                          .y = 62,
                          .w = 48,
                          .h = 18,
                          .size = 12,
                          .font = 1,
                          .text = "edit",
                          .cursor = 2,
                          .anchor = 4,
                          .bg = 0xffffff,
                          .color = 0x000000,
                          .selection_bg = 0x0000ff,
                          .selection_color = 0xffffff,
                          .paint_after = a->npaint};
  GpuCapture capture = {.text = text,
                        .editor = editor,
                        .image = image,
                        .retain_three = retain,
                        .release_three = release,
                        .scale = scale};
  gpu_pictures_begin(a, scale, 1);
  GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
  gpu_pictures_end(a);
  free(a);
  return s;
}

EMSCRIPTEN_KEEPALIVE const char *test_error(void) {
  return error;
}

EMSCRIPTEN_KEEPALIVE int test_real_draws(void) {
  return real_draws;
}

EMSCRIPTEN_KEEPALIVE int test_ready(void) {
  return ready;
}

EMSCRIPTEN_KEEPALIVE int test_three_draws(void) {
  return three_draws;
}

EMSCRIPTEN_KEEPALIVE int test_three_width(void) {
  return three_width;
}

EMSCRIPTEN_KEEPALIVE int test_restored(void) {
  return restored;
}

/* The width of the picture, or of data that is none; below zero while it's unknown. */
EMSCRIPTEN_KEEPALIVE int test_width(int damaged) {
  AppImage picture = {.bytes = damaged ? raw : png,
                      .length = damaged ? sizeof raw : sizeof png,
                      .resource = damaged ? 3 : 2,
                      .mime = "image/png"};
  int width = 0, height = 0, known = measure(&picture, &width, &height);
  return known < 0 ? -1 : known ? width : 0;
}

static unsigned char *half_alpha(const AppImage *image, int *w, int *h) {
  (void)image;
  unsigned char *pixels = malloc(16);
  *w = *h = 2;
  return pixels ? memcpy(pixels,
                         "\377\377\377\200\377\377\377\200"
                         "\377\377\377\200\377\377\377\200",
                         16)
                : NULL;
}

/* The middle pixel of a red plane on blue, as RGBA. Cutouts: 0 leaves the
 * alpha alone, 1 covers samples by opacity, 2 by a texture above the alpha
 * test and 3 by a texture below it. */
EMSCRIPTEN_KEEPALIVE unsigned test_coverage(int cutout) {
  Bundle *shown = bundle;
  bundle = calloc(1, sizeof *bundle);
  int root = node("threeCanvas", -1);
  scene3d_number(bundle->node[root].scene3d, "samples", 4);
  scene3d_number(bundle->node[root].scene3d, "flat", 1);
  int background = node("color", root);
  scene3d_text(bundle->node[background].scene3d, "attach", "background");
  scene3d_argument_text(bundle->node[background].scene3d, 0, "#0000ff");
  int mesh = node("mesh", root), geometry = node("planeGeometry", mesh);
  for (int i = 0; i < 2; i++) {
    scene3d_argument_number(bundle->node[geometry].scene3d, i, 40);
  }
  Scene3dNode *material = bundle->node[node("meshBasicMaterial", mesh)].scene3d;
  scene3d_text(material, "color", "#ff0000");
  scene3d_number(material, "alphaToCoverage", cutout != 0);
  if (cutout < 2) {
    scene3d_number(material, "opacity", .5);
  } else {
    scene3d_image(material, "map",
                  (AppImage){.resource = 9, .bytes = raw, .length = sizeof raw});
    scene3d_number(material, "alphaTest", cutout == 2 ? .4 : .6);
  }
  scene3d_layout(bundle, root, 0, 0, 8, 8);

  GLuint color, framebuffer;
  glGenTextures(1, &color);
  glBindTexture(GL_TEXTURE_2D, color);
  glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 8, 8);
  glGenFramebuffers(1, &framebuffer);
  glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
  ThreeSurface *multisampled = three_surface_create(half_alpha);
  three_surface_draw_into(multisampled, &bundle->node[root].scene3d->scene, framebuffer,
                          8, 8);
  unsigned char pixel[4] = {0};
  glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
  glReadPixels(4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  unsigned failed = glGetError();
  three_surface_destroy(multisampled);
  glDeleteFramebuffers(1, &framebuffer);
  glDeleteTextures(1, &color);
  for (int i = 0; i < bundle->nnode; i++) {
    scene3d_dispose(bundle->node[i].scene3d);
  }
  free(bundle);
  bundle = shown;
  return failed ? 0
                : (unsigned)pixel[0] << 24 | pixel[1] << 16 | pixel[2] << 8 | pixel[3];
}

static void context_changed(int there) {
  if (there) {
    restored++;
  } else {
    three_surface_destroy(surface);
    surface = NULL;
  }
}

EMSCRIPTEN_KEEPALIVE int test_open(void) {
  unsigned char pixels[16];
  for (int i = 0; i < 4; i++) {
    pixels[i * 4] = pixels[i * 4 + 1] = 0;
    pixels[i * 4 + 2] = pixels[i * 4 + 3] = 255;
  }
  photo = gpu_image_create(&(GpuPixels){pixels, 2, 2, 8, 0});
  raw[0] = raw[4] = 2;
  for (int i = 0; i < 4; i++) {
    raw[8 + i * 4 + 2] = raw[8 + i * 4 + 3] = 255;
  }
  GpuRenderHost host = {.three = three, .three_samples = samples};
  gpu = web_gpu_open("#canvas", &host, context_changed, error, sizeof error);
  return photo && gpu;
}

EMSCRIPTEN_KEEPALIVE int test_present(int width, int height, int recapture, int force,
                                      float density) {
  GpuScene *next = NULL;
  scale = density;
  if (recapture && !(next = capture())) {
    return -2;
  }
  return web_gpu_present(gpu, next, width, height, force, error, sizeof error);
}

EMSCRIPTEN_KEEPALIVE void test_close(void) {
  web_gpu_current(gpu);
  three_surface_destroy(surface);
  gpu_three_cache_destroy(frames);
  web_gpu_close(gpu);
  gpu_image_release(photo);
  gpu = NULL;
  photo = NULL;
}
