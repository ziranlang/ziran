/* Exercise the real X11 image cache and GPU renderer at the first scene boundary. */
#include "platform/x11/images.h"
#include "platform/gpu/renderer.h"
#include "ui/layout/images.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <assert.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static X11ImageHost images;
static pthread_t main_thread;
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t released = PTHREAD_COND_INITIALIZER;
static int allowed;

static int (*measure_image)(const AppImage *, int *, int *);

/* Registration seams only: image decoding, scenes, textures and rendering are real. */
void layout_image_measure_host(int (*measure)(const AppImage *, int *, int *)) {
  assert(measure);
  measure_image = measure;
}

void x11_image_host(const X11ImageHost *host) {
  assert(host->capture == x11_image_capture);
  images = *host;
}

_Noreturn void x11_gpu_exit(void) {
  abort();
}

float x11_gpu_scale(void) {
  return 1;
}

static unsigned char *later(const AppImage *source, int *w, int *h) {
  (void)source;
  assert(!pthread_equal(pthread_self(), main_thread));
  pthread_mutex_lock(&gate);
  while (!allowed) {
    pthread_cond_wait(&released, &gate);
  }
  pthread_mutex_unlock(&gate);
  unsigned char *pixels = malloc(4);
  assert(pixels);
  memcpy(pixels, (unsigned char[]){0, 255, 0, 255}, 4);
  *w = *h = 1;
  return pixels;
}

static int capture(void *user, GpuBuilder *builder, const AppImage *image) {
  (void)user;
  return x11_image_capture(builder, image);
}

static void pixel(int x, int r, int g, int b) {
  unsigned char value[4];
  glReadPixels(x, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, value);
  /* JPEG rounds. */
  assert(abs(value[0] - r) < 3 && abs(value[1] - g) < 3 && abs(value[2] - b) < 3 &&
         value[3] == 255);
}

static void draw(GpuRenderer *renderer, App *app, int green) {
  images.begin(app);
  char error[256];
  GpuScene *scene =
      gpu_scene_capture(app, &(GpuCapture){.image = capture}, error, sizeof error);
  images.end(app);
  assert(scene);
  assert(gpu_renderer_draw(renderer, scene, 0, 1) == 1);
  pixel(8, 255, 128, 0); /* Foreground is present in the very first rendered scene. */
  pixel(24, 0, green ? 255 : 0, green ? 0 : 255);
  assert(glGetError() == GL_NO_ERROR);
  gpu_scene_destroy(scene);
}

static int refused;

static void refuse(void *source, int resource, int decoded) {
  (void)source;
  refused |= resource == 3 && !decoded;
}

/* A photo of 20 million pixels is decoded smaller, and its start tells its size. */
static void photo(GpuRenderer *renderer, App *app) {
  GdkPixbuf *pixels = gdk_pixbuf_new(GDK_COLORSPACE_RGB, 0, 8, 5000, 4000);
  gdk_pixbuf_fill(pixels, 0xff8000ff);
  gchar *bytes;
  gsize length;
  assert(gdk_pixbuf_save_to_buffer(pixels, &bytes, &length, "jpeg", NULL, NULL));
  g_object_unref(pixels);
  AppImage *image = &app->image[0];
  *image = (AppImage){.resource = -1,
                      .bytes = (unsigned char *)bytes,
                      .length = length,
                      .mime = "image/jpeg",
                      .w = 16,
                      .h = 32};
  int w = 0, h = 0;
  AppImage start = *image;
  start.length = 8192;
  assert(measure_image(image, &w, &h) && w == 5000 && h == 4000);
  assert(measure_image(&start, &w, &h) && w == 5000 && h == 4000);
  app->image[1].bytes = (const unsigned char[]){1, 0, 0, 0, 1, 0, 0, 0, 0, 255, 0, 255};
  app->image[1].length = 12;
  app->image[1].mime = "image/x-ziran-rgba";
  app->image[1].resource = 2;
  char error[256];
  images.begin(app);
  gpu_scene_destroy(
      gpu_scene_capture(app, &(GpuCapture){.image = capture}, error, sizeof error));
  images.end(app);
  struct pollfd ready = {.fd = images.descriptor(), .events = POLLIN};
  assert(poll(&ready, 1, 5000) == 1 && images.collect() == 1);
  app->image[0].object_fit = OBJECT_COVER;
  app->image[0].object_x = app->image[0].object_y = 50;
  draw(renderer, app, 1);
  /* A damaged size of 4 billion pixels has no picture and no size. */
  unsigned char *frame = (unsigned char *)bytes;
  while (frame[0] != 0xff || frame[1] != 0xc0) {
    frame++;
  }
  frame[5] = frame[7] = 0xff;
  image->resource = -3;
  refused = 0;
  assert(!measure_image(image, &w, &h));
  image->result = refuse;
  for (int round = 0; round < 5 && !refused; round++) {
    images.begin(app);
    gpu_scene_destroy(
        gpu_scene_capture(app, &(GpuCapture){.image = capture}, error, sizeof error));
    images.end(app);
    assert(refused || poll(&ready, 1, 5000) == 1);
    images.collect();
  }
  assert(refused);
  g_free(bytes);
}

int main(void) {
  main_thread = pthread_self();
  EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  EGLint major, minor, count;
  assert(eglInitialize(display, &major, &minor));
  assert(eglBindAPI(EGL_OPENGL_ES_API));
  EGLint attributes[] = {EGL_SURFACE_TYPE,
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
  assert(eglChooseConfig(display, attributes, &config, 1, &count) && count);
  EGLint context_attributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  EGLint surface_attributes[] = {EGL_WIDTH, 32, EGL_HEIGHT, 32, EGL_NONE};
  EGLContext context =
      eglCreateContext(display, config, EGL_NO_CONTEXT, context_attributes);
  EGLSurface surface = eglCreatePbufferSurface(display, config, surface_attributes);
  assert(eglMakeCurrent(display, surface, surface, context));
  x11_image_decoder("image/x-later-test", later);
  static const unsigned char foreground[] = {1, 0, 0, 0, 1, 0, 0, 0, 255, 128, 0, 255};
  static const unsigned char background_later[] = {1};
  for (int cycle = 0; cycle < 2; cycle++) {
    allowed = 0;
    x11_images_prepare();
    App *app = calloc(1, sizeof *app);
    assert(app);
    app->w = app->h = 32;
    app->bg = 0x0000ff;
    app->nimage = app->npaint = 1;
    app->image[0] = (AppImage){.resource = 0,
                               .bytes = foreground,
                               .length = sizeof foreground,
                               .mime = "image/x-ziran-rgba",
                               .w = 16,
                               .h = 32};
    app->paint[0] = (AppPaint){.kind = PaintImage, .index = 0};
    char error[256];
    GpuRenderer *renderer = gpu_renderer_create(NULL, error, sizeof error);
    assert(renderer);
    draw(renderer, app, 0);
    assert(eglSwapBuffers(display, surface));
    assert(images.descriptor() == -1); /* No startup decode was queued. */
    app->nimage = app->npaint = 2;
    app->image[1] = (AppImage){.resource = 1,
                               .bytes = background_later,
                               .length = sizeof background_later,
                               .mime = "image/x-later-test",
                               .x = 16,
                               .w = 16,
                               .h = 32};
    app->paint[1] = (AppPaint){.kind = PaintImage, .index = 1};
    draw(renderer, app, 0); /* Must return while the later decoder is gated. */
    pthread_mutex_lock(&gate);
    allowed = 1;
    pthread_cond_signal(&released);
    pthread_mutex_unlock(&gate);
    struct pollfd ready = {.fd = images.descriptor(), .events = POLLIN};
    assert(ready.fd >= 0 && poll(&ready, 1, 5000) == 1);
    assert(images.collect() == 1);
    draw(renderer, app, 1);
    photo(renderer, app);
    gpu_renderer_destroy(renderer);
    images.close();
    free(app);
  }
  eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroySurface(display, surface);
  eglDestroyContext(display, context);
  eglTerminate(display);
  puts("PASS first presented artwork; later decoding stays asynchronous; large photos; "
       "reopen resets startup");
  return 0;
}
