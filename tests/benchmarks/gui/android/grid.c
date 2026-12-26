/* Measure completed GLES frames independently of window swap and panel cadence.
 * A moving grid has two rounded layers, a placeholder and a cached thumbnail. */
#include "platform/gpu/renderer.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { Width = 720, Height = 1560, Tiles = 30, Side = 256, Warm = 30, Frames = 180 };

static int tile(void *user, GpuBuilder *b, const AppImage *im) {
  (void)user;
  return gpu_builder_image(b, (GpuImage *)im->source, im->x, im->y, im->w, im->h, 2,
                           0xffffffff, 0, 0, 1, 1);
}

static GpuScene *grid(void) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = Width;
  a->h = Height;
  AppClip port = {0, 0, Width, Height};
  unsigned char *data = malloc(Side * Side * 4);
  assert(data);
  for (int i = 0; i < Tiles; i++) {
    for (int j = 0; j < Side * Side; j++) {
      data[4 * j] = (j % Side) ^ i;
      data[4 * j + 1] = (j / Side) + i;
      data[4 * j + 2] = j * 7 + i * 31;
      data[4 * j + 3] = 255;
    }
    GpuImage *img = gpu_image_create(&(GpuPixels){data, Side, Side, Side * 4, 0});
    assert(img);
    int x = i % 3 * 240, y = i / 3 * 240;
    a->rect[a->nrect++] =
        (AppRect){.x = x, .y = y, .w = 238, .h = 238, .radius = 2, .color = 0x778899};
    a->image[a->nimage++] =
        (AppImage){.x = x, .y = y, .w = 238, .h = 238, .source = img};
    a->paint[a->npaint++] =
        (AppPaint){.kind = PaintRect, .index = i, .clip = port, .clipped = 1};
    a->paint[a->npaint++] =
        (AppPaint){.kind = PaintImage, .index = i, .clip = port, .clipped = 1};
  }
  free(data);
  AppPose poses[8];
  for (int i = 0; i < 8; i++) {
    poses[i] = (AppPose){.time = 100 + i * 500,
                         .transform = {1, 0, 0, 1, 0, i % 2 ? -720 : 0},
                         .opacity = 1};
  }
  AppSlide slide = {.to = a->npaint, .port = port, .count = 8, .pose = poses};
  a->ahead = &(AppAhead){.time = 100, .slides = 1, .slide = &slide};
  char error[256];
  GpuScene *s = gpu_scene_capture(a, &(GpuCapture){.image = tile}, error, sizeof error);
  assert(s && gpu_scene_batch_count(s) >= Tiles);
  for (int i = 0; i < Tiles; i++) {
    gpu_image_release((GpuImage *)a->image[i].source);
  }
  free(a);
  return s;
}

static double ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000. + t.tv_nsec / 1e6;
}

static int compare(const void *a, const void *b) {
  double d = *(const double *)a - *(const double *)b;
  return (d > 0) - (d < 0);
}

int main(void) {
  EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  assert(eglInitialize(d, NULL, NULL));
  EGLConfig c;
  EGLint n;
  assert(
      eglChooseConfig(d,
                      (EGLint[]){EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE,
                                 EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                                 EGL_BLUE_SIZE, 8, EGL_NONE},
                      &c, 1, &n) &&
      n);
  EGLSurface surface = eglCreatePbufferSurface(
      d, c, (EGLint[]){EGL_WIDTH, Width, EGL_HEIGHT, Height, EGL_NONE});
  EGLContext context = eglCreateContext(
      d, c, EGL_NO_CONTEXT, (EGLint[]){EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE});
  assert(eglMakeCurrent(d, surface, surface, context));
  char error[512];
  GpuRenderer *r = gpu_renderer_create(NULL, error, sizeof error);
  assert(r);
  GpuScene *s = grid();
  printf("%s, %dx%d, %zu batches\n", glGetString(GL_RENDERER), Width, Height,
         gpu_scene_batch_count(s));
  double samples[Frames], total = 0;
  unsigned char first[4], moved[4];
  int late = 0;
  for (int i = 1; i <= Warm + Frames; i++) {
    double start = ms();
    assert(gpu_scene_move(s, 100 + i * (1000. / 60), NULL));
    assert(gpu_renderer_draw(r, s, 0, 1) == 1);
    glFinish();
    double cost = ms() - start;
    /* Outside the measured frames, check the pattern actually moves. */
    if (i == 1) {
      glReadPixels(110, 110, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, first);
    } else if (i == Warm) {
      glReadPixels(110, 110, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, moved);
      assert(memcmp(first, moved, 3));
    }
    if (i > Warm) {
      samples[i - Warm - 1] = cost;
      total += cost;
      late += cost > 1000. / 60;
    }
  }
  assert(glGetError() == GL_NO_ERROR);
  qsort(samples, Frames, sizeof *samples, compare);
  printf("%d completed frames, %.2f fps, median %.2f ms, p95 %.2f ms, max %.2f ms, %d "
         "over 16.67 ms\n",
         Frames, 1000 * Frames / total, samples[Frames / 2],
         samples[Frames * 95 / 100 - 1], samples[Frames - 1], late);
  gpu_scene_destroy(s);
  gpu_renderer_destroy(r);
  eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroySurface(d, surface);
  eglDestroyContext(d, context);
  eglTerminate(d);
}
