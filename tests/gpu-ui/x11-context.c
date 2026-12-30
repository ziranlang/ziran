#include "platform/x11/gpu.h"
#include <GLES3/gl3.h>
#include <X11/Xutil.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
  const char *display;
  Window window;
} Test;

static double milliseconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return now.tv_sec * 1000.0 + now.tv_nsec / 1000000.0;
}

static unsigned long at(Display *display, Window window, int x, int y);

static void *render(void *argument) {
  Test *test = argument;
  char error[256];
  X11Gpu *gpu = x11_gpu_open(test->display, test->window, error, sizeof error);
  if (!gpu) {
    fprintf(stderr, "%s\n", error);
  }
  assert(gpu);
  assert(x11_gpu_context(gpu) == eglGetCurrentContext());
  assert(x11_gpu_display(gpu) == eglGetCurrentDisplay());
  printf("GL renderer: %s\nGL version: %s\n", glGetString(GL_RENDERER),
         glGetString(GL_VERSION));
  glViewport(0, 0, 64, 64);
  glClearColor(0.25f, 0.5f, 0.75f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  unsigned char pixel[4] = {0};
  glReadPixels(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  assert(pixel[0] >= 63 && pixel[0] <= 65);
  assert(pixel[1] >= 127 && pixel[1] <= 129);
  assert(pixel[2] >= 190 && pixel[2] <= 192);
  assert(glGetError() == GL_NO_ERROR);
  double start = milliseconds();
  for (int i = 0; i < 20; ++i) {
    glClear(GL_COLOR_BUFFER_BIT);
    assert(x11_gpu_present(gpu, error, sizeof error));
  }
  printf("20 clear/present mean: %.3f ms\n", (milliseconds() - start) / 20);
  // Resize after the old surface has been presented. Check both edges of the
  // very first new frame, before another update can repair stale pixels.
  Display *owner = XOpenDisplay(test->display);
  assert(owner);
  for (int i = 0; i < 4; i++) {
    int w = i % 2 ? 64 : 120, h = i % 2 ? 64 : 96;
    // The renderer acquires the back buffer before deciding what to repaint.
    (void)x11_gpu_buffer_age(gpu);
    XResizeWindow(owner, test->window, w, h);
    XSync(owner, False);
    assert(x11_gpu_size(gpu, w, h, error, sizeof error));
    (void)x11_gpu_buffer_age(gpu);
    glViewport(0, 0, w, h);
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, h - 1, w, 1);
    glClearColor(0, 1, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    assert(x11_gpu_present(gpu, error, sizeof error));
    double deadline = milliseconds() + 1000;
    while (at(owner, test->window, w - 1, 0) != 0x00ff00 ||
           at(owner, test->window, w - 1, h - 1) != 0xff0000) {
      assert(milliseconds() < deadline);
      nanosleep(&(struct timespec){0, 1000000}, NULL);
    }
  }
  XCloseDisplay(owner);
  x11_gpu_close(gpu);
  assert(eglGetCurrentContext() == EGL_NO_CONTEXT);
  return NULL;
}

typedef struct {
  const char *display;
  Window window;
  int width, height, frames;
  double seconds, processor;
  int missing; /* This computer has no GPU of its own. */
} Device;

static void box(int x, int y, int width, int height, float red, float green,
                float blue) {
  glScissor(x, y, width, height);
  glClearColor(red, green, blue, 1);
  glClear(GL_COLOR_BUFFER_BIT);
}

static unsigned long at(Display *display, Window window, int x, int y) {
  XImage *image = XGetImage(display, window, x, y, 1, 1, AllPlanes, ZPixmap);
  assert(image);
  unsigned long pixel = XGetPixel(image, 0, 0) & 0xffffff;
  XDestroyImage(image);
  return pixel;
}

static void *render_device(void *argument) {
  Device *test = argument;
  char error[256] = "";
  X11Gpu *gpu = x11_gpu_open(test->display, test->window, error, sizeof error);
  if (!gpu) {
    puts(error);
    abort();
  }
  assert(!error[0]);
  const char *renderer = (const char *)glGetString(GL_RENDERER);
  printf("Device renderer: %s\n", renderer);
  Display *display = XOpenDisplay(test->display);
  assert(display);
  int width = test->width, height = test->height;
  if (strstr(renderer, "llvmpipe") || strstr(renderer, "softpipe")) {
    /* No GPU: the processor draws the window. */
    assert(x11_gpu_size(gpu, width, height, error, sizeof error));
    glClearColor(1, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    assert(x11_gpu_present(gpu, error, sizeof error));
    /* The server shows the picture some time after the swap. */
    double start = milliseconds();
    while (at(display, test->window, width - 1, height - 1) != 0xff0000) {
      assert(milliseconds() - start < 5000);
    }
    assert(at(display, test->window, 0, 0) == 0xff0000);
    test->missing = 1;
    XCloseDisplay(display);
    x11_gpu_close(gpu);
    assert(eglGetCurrentContext() == EGL_NO_CONTEXT);
    return NULL;
  }
  glEnable(GL_SCISSOR_TEST);

  /* The whole picture: red at the top, blue at the bottom. */
  assert(x11_gpu_size(gpu, width, height, error, sizeof error));
  assert(x11_gpu_buffer_age(gpu) == 0);
  box(0, 0, width, height, 0, 0, 1);
  box(0, height / 2, width, height - height / 2, 1, 0, 0);
  assert(x11_gpu_present(gpu, error, sizeof error));
  assert(x11_gpu_buffer_age(gpu) == 1);
  assert(at(display, test->window, 0, 0) == 0xff0000);
  assert(at(display, test->window, width - 1, height - 1) == 0x0000ff);

  /* Only the damage reaches the window. */
  box(0, 0, width, height, 0, 1, 0);
  const int damage[4] = {8, height - 20, 16, 12};
  assert(x11_gpu_present_region(gpu, damage, error, sizeof error));
  assert(at(display, test->window, 8, 8) == 0x00ff00);
  assert(at(display, test->window, 23, 19) == 0x00ff00);
  assert(at(display, test->window, 7, 8) == 0xff0000);
  assert(at(display, test->window, 24, 19) == 0xff0000);
  assert(at(display, test->window, 8, 7) == 0xff0000);
  assert(at(display, test->window, 8, 20) == 0xff0000);

  /* Smaller, then larger than any size before. */
  const int sizes[][2] = {{width - 9, height - 7}, {width + 300, height + 300}};
  for (int i = 0; i < 2; i++) {
    int w = sizes[i][0], h = sizes[i][1];
    XResizeWindow(display, test->window, w, h);
    XSync(display, False);
    assert(x11_gpu_size(gpu, w, h, error, sizeof error));
    assert(x11_gpu_buffer_age(gpu) == 0);
    box(0, 0, w, h, 1, 1, 0);
    box(w - 1, 0, 1, 1, 0, 1, 1);
    assert(x11_gpu_present_region(gpu, damage, error, sizeof error));
    assert(at(display, test->window, 0, 0) == 0xffff00);
    assert(at(display, test->window, w - 2, h - 1) == 0xffff00);
    assert(at(display, test->window, w - 1, h - 1) == 0x00ffff);
  }
  const int outside[4] = {0, 0, width + 301, 1};
  assert(!x11_gpu_present_region(gpu, outside, error, sizeof error));
  assert(glGetError() == GL_NO_ERROR);

  /* Whole pictures, as when a list scrolls. */
  XResizeWindow(display, test->window, width, height);
  XSync(display, False);
  assert(x11_gpu_size(gpu, width, height, error, sizeof error));
  struct timespec used;
  double start = milliseconds();
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &used);
  double before = used.tv_sec * 1000.0 + used.tv_nsec / 1000000.0;
  for (int i = 0; i < test->frames; i++) {
    box(0, 0, width, height, (float)(i % 2), 0.5f, 0.5f);
    assert(x11_gpu_present(gpu, error, sizeof error));
  }
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &used);
  test->processor = used.tv_sec * 1000.0 + used.tv_nsec / 1000000.0 - before;
  test->seconds = (milliseconds() - start) / 1000;
  XCloseDisplay(display);
  x11_gpu_close(gpu);
  assert(eglGetCurrentContext() == EGL_NO_CONTEXT);
  return NULL;
}

/* Two windows share the device, and closing one must leave the other alone. */
static int device(int width, int height, int frames) {
  char error[256];
  Display *display = XOpenDisplay(NULL);
  assert(display);
  Device tests[2];
  pthread_t threads[2];
  for (int i = 0; i < 2; i++) {
    XSetWindowAttributes attributes = {.override_redirect = True};
    Window window = XCreateWindow(display, DefaultRootWindow(display), 0, 0, width,
                                  height, 0, CopyFromParent, InputOutput,
                                  CopyFromParent, CWOverrideRedirect, &attributes);
    /* Separate places, so that both can be read back. */
    XMoveWindow(display, window, i ? width + 310 : 0, 0);
    XMapWindow(display, window);
    tests[i] = (Device){DisplayString(display),  window, width, height,
                        i ? frames : frames / 2, 0,      0,     0};
  }
  XSync(display, False);
  for (int i = 0; i < 2; i++) {
    assert(!pthread_create(&threads[i], NULL, render_device, &tests[i]));
  }
  for (int i = 0; i < 2; i++) {
    assert(!pthread_join(threads[i], NULL));
  }
  int missing = tests[0].missing && tests[1].missing;
  for (int i = 0; i < 2 && !missing; i++) {
    printf("%d pictures of %dx%d: %.1f per second, %.2f ms processor time each\n",
           tests[i].frames, width, height, tests[i].frames / tests[i].seconds,
           tests[i].processor / tests[i].frames);
  }
  assert(!setenv("ZIRAN_X11_GPU", "fast", 1));
  assert(!x11_gpu_open(NULL, tests[0].window, error, sizeof error));
  assert(!strcmp(error, "ZIRAN_X11_GPU must be \"device\" or unset"));
  XCloseDisplay(display);
  if (missing) {
    puts("Two windows without a GPU were drawn by the processor");
    return 3;
  }
  puts("Device pictures, damage, sizes and two windows passed");
  return 0;
}

int main(int count, char **arguments) {
  assert(XInitThreads());
  if (count == 4) {
    assert(!setenv("ZIRAN_X11_GPU", "device", 1));
    return device(atoi(arguments[1]), atoi(arguments[2]), atoi(arguments[3]));
  }
  Display *display = XOpenDisplay(NULL);
  assert(display);
  Window window =
      XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 64, 64, 0, 0, 0);
  XMapWindow(display, window);
  XSync(display, False);
  Test test = {DisplayString(display), window};
  for (int i = 0; i < 3; ++i) {
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, render, &test));
    assert(!pthread_join(thread, NULL));
    assert(eglGetCurrentContext() == EGL_NO_CONTEXT);
  }
  XDestroyWindow(display, window);
  XCloseDisplay(display);
  char error[256];
  assert(!x11_gpu_open("invalid-display", 0, error, sizeof error));
  assert(error[0]);
  assert(!x11_gpu_present(NULL, error, sizeof error));
  x11_gpu_close(NULL);
  puts("X11 EGL render-thread lifecycle passed");
  return 0;
}
