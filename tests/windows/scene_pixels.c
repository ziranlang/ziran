/* Fixed-scene fixture for cross-host renderer pixel comparison.
 *
 * Builds one deterministic scene — rounded rect, masked glyphs, a fixed
 * image, an opacity blend, a circle clip, a nested transform, a CPU
 * shadow, a CSS border box and a CPU gradient — draws it through the
 * shared GLES3 renderer on an EGL pbuffer and writes the whole frame as
 * raw RGBA to argv[1]. The scene carries no fonts, no time and no
 * pointers, so any pixel difference between hosts comes from the GL
 * implementation. Run on the Linux baseline and under Wine's ANGLE by
 * tests/windows/pixels.py.
 */
#include "platform/gpu/renderer.h"
#include "platform/gpu/internal.h"
#include "ui/css/border_types.h"
#include "ui/css/gradient.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void bundle_fatal(const char *format, ...);

static int text(void *u, GpuBuilder *b, const AppText *t) {
  (void)u;
  static unsigned char mask[64];
  memset(mask, 255, sizeof mask);
  GpuPixels p = {mask, 8, 8, 8, 1};
  return gpu_builder_glyph(b, &p, (float)t->x, (float)t->y, t->color) &&
         gpu_builder_glyph(b, &p, (float)t->x + 8, (float)t->y, t->color);
}

static int image(void *u, GpuBuilder *b, const AppImage *im) {
  (void)u;
  static unsigned char pixels[16];
  for (int i = 0; i < 4; i++) {
    pixels[i * 4] = pixels[i * 4 + 1] = 0;
    pixels[i * 4 + 2] = pixels[i * 4 + 3] = 255;
  }
  GpuPixels p = {pixels, 2, 2, 8, 0};
  return gpu_builder_texture(b, &p, im->x, im->y, im->w, im->h, 0, 0xffffffff);
}

static void rect(App *a, int x, int y, int w, int h, int radius, unsigned long color) {
  int n = a->nrect++;
  a->rect[n] =
      (AppRect){.x = x, .y = y, .w = w, .h = h, .radius = radius, .color = color};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintRect, .index = n};
}

int main(int argc, char **argv) {
  assert(argc == 2 || argc == 3);
  EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  EGLint major, minor;
  assert(eglInitialize(display, &major, &minor));
  assert(eglBindAPI(EGL_OPENGL_ES_API));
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
         surface_attrs[] = {EGL_WIDTH, 128, EGL_HEIGHT, 128, EGL_NONE};
  EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, context_attrs);
  EGLSurface surface = eglCreatePbufferSurface(display, config, surface_attrs);
  assert(eglMakeCurrent(display, surface, surface, context));
  printf("GL renderer: %s\nGL version: %s\n", glGetString(GL_RENDERER),
         glGetString(GL_VERSION));

  int stage = argc > 2 ? atoi(argv[2]) : 9;
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  if (stage >= 1) {
    rect(a, 4, 4, 40, 40, 10, 0xff0000);
  }
  if (stage >= 2) {
    a->ntext = 1;
    static char label[] = "xy";
    a->text[0] =
        (AppText){.text = label, .x = 30, .y = 50, .size = 8, .color = 0xffffff};
    a->paint[a->npaint++] = (AppPaint){.kind = PaintText};
  }
  if (stage >= 3) {
    a->nimage = 1;
    a->image[0] = (AppImage){.x = 70, .y = 5, .w = 8, .h = 8};
    a->paint[a->npaint++] = (AppPaint){.kind = PaintImage};
  }
  if (stage >= 4) {
    a->paint[a->npaint++] = (AppPaint){.kind = PaintOpacityBegin, .index = 32768};
    rect(a, 4, 70, 20, 20, 0, 0xff0000);
    rect(a, 14, 70, 20, 20, 0, 0xff0000);
    a->paint[a->npaint++] = (AppPaint){.kind = PaintOpacityEnd};
  }
  if (stage >= 5) {
    rect(a, 90, 70, 30, 30, 0, 0xff0000);
    a->paint[a->npaint - 1].shape_count = 1;
    a->paint[a->npaint - 1].shape =
        (AppShape){.kind = APP_SHAPE_CIRCLE, .x = 90, .y = 70, .w = 30, .h = 30};
  }
  if (stage >= 6) {
    a->paint[a->npaint++] = (AppPaint){.kind = PaintTransformBegin};
    a->paint[a->npaint++] = (AppPaint){
        .kind = PaintTransformBegin, .index = 1, .transform = {1, 0, 0, 1, 30, 0}};
    rect(a, 2, 100, 10, 10, 0, 0xff0000);
    a->paint[a->npaint++] = (AppPaint){.kind = PaintTransformEnd};
  }
  if (stage >= 7) {
    rect(a, 50, 100, 20, 20, 4, 0xffffff);
    a->rect[a->nrect - 1].shadows = (BoxShadows){
        .count = 1, .layers = {{.x = 3, .y = 3, .blur = 4, .color = 0x800000ff}}};
  }
  if (stage >= 8) {
    rect(a, 60, 20, 20, 40, 6, 0x0000ff);
    CssBorderPaint *paint = &a->rect[a->nrect - 1].css_box;
    paint->active = 1;
    for (int i = 0; i < 4; i++) {
      paint->width[i] = 4;
      paint->color[i] = 0xff00ff00;
      paint->style[i] = CSS_BORDER_SOLID;
      paint->shape[i] = 1;
    }
  }
  if (stage >= 9) {
    static CssGradient gradient = {.direction_y = 1, .count = 2};
    gradient.stops[0].color = 0xffff0000;
    gradient.stops[1].color = 0xff0000ff;
    rect(a, 100, 20, 20, 40, 0, 0x00ff00);
    a->rect[a->nrect - 1].background_gradient = &gradient;
  }

  GpuCapture capture = {.text = text, .image = image};
  char error[512];
  GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
  if (!s) {
    fprintf(stderr, "capture: %s\n", error);
    abort();
  }
  GpuRenderHost host = {0};
  GpuRenderer *renderer = gpu_renderer_create(&host, error, sizeof error);
  if (!renderer) {
    fprintf(stderr, "create: %s\n", error);
    abort();
  }
  gpu_renderer_viewport(renderer, 0, 0);
  if (gpu_renderer_draw(renderer, s, 0, 0) != 1) {
    fprintf(stderr, "draw: %s\n", gpu_renderer_error(renderer));
    abort();
  }
  static unsigned char frame[128 * 128 * 4], flipped[128 * 128 * 4];
  glReadPixels(0, 0, 128, 128, GL_RGBA, GL_UNSIGNED_BYTE, frame);
  assert(glGetError() == GL_NO_ERROR);
  FILE *out = fopen(argv[1], "wb");
  assert(out);
  /* glReadPixels yields bottom-up rows; the file stores top-down rows so
   * dump coordinates match scene coordinates. */
  for (int y = 0; y < 128; y++) {
    memcpy(flipped + (size_t)y * 128 * 4, frame + (size_t)(127 - y) * 128 * 4, 128 * 4);
  }
  assert(fwrite(flipped, 1, sizeof flipped, out) == sizeof flipped);
  assert(!fclose(out));
  gpu_renderer_destroy(renderer);
  gpu_scene_destroy(s);
  free(a);
  eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroySurface(display, surface);
  eglDestroyContext(display, context);
  eglTerminate(display);
  printf("scene frame written\n");
  return 0;
}
