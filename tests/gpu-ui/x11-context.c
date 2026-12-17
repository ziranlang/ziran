#include "platform/x11/gpu.h"
#include <GLES3/gl3.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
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
  /* Readback is test-only: check the actual default framebuffer. */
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
  x11_gpu_close(gpu);
  assert(eglGetCurrentContext() == EGL_NO_CONTEXT);
  return NULL;
}

int main(void) {
  assert(XInitThreads());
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
