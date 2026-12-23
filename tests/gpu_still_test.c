/* A 3D frame that is drawn again comes from its last picture. */
#include "../modules/three/surface.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>

static GLuint target, color;

static unsigned char *no_picture(const AppImage *image, int *w, int *h) {
  (void)image;
  *w = *h = 0;
  return NULL;
}

/* Draws a frame of this red and returns the red that is shown. */
static int shown(ThreeSurface *surface, uint64_t serial, float red, int size) {
  Scene3d scene = {.width = size, .height = size, .has_background = 1};
  scene.background[0] = red;
  glBindRenderbuffer(GL_RENDERBUFFER, color);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, size, size);
  glBindFramebuffer(GL_FRAMEBUFFER, target);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                            color);
  glClearColor(0, 1, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  three_surface_draw_frame(surface, &scene, serial, target, size, size);
  unsigned char pixel[4];
  glBindFramebuffer(GL_READ_FRAMEBUFFER, target);
  glReadPixels(size - 1, size - 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  return pixel[1] || glGetError() ? -1 : pixel[0];
}

static void expect(int got, int wanted, const char *what) {
  if (abs(got - wanted) > 1) {
    fprintf(stderr, "%s: red %d instead of %d\n", what, got, wanted);
    exit(1);
  }
}

int main(void) {
  EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  EGLConfig config;
  EGLint count;
  const EGLint wanted[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE,
                           EGL_PBUFFER_BIT, EGL_NONE};
  const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  if (!eglInitialize(display, NULL, NULL) || !eglBindAPI(EGL_OPENGL_ES_API) ||
      !eglChooseConfig(display, wanted, &config, 1, &count) || !count ||
      !eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                      eglCreateContext(display, config, EGL_NO_CONTEXT, version))) {
    fprintf(stderr, "no GLES 3 context\n");
    return 1;
  }
  glGenFramebuffers(1, &target);
  glGenRenderbuffers(1, &color);
  ThreeSurface *surface = three_surface_create(no_picture);
  expect(shown(surface, 1, 1, 64), 255, "first picture");
  /* The scene differs only here, to tell a new picture from the kept one. */
  expect(shown(surface, 1, 0, 64), 0, "second picture, which is kept");
  expect(shown(surface, 1, 1, 64), 0, "third picture, the kept one");
  expect(shown(surface, 1, 1, 32), 255, "the frame in another size");
  for (int moving = 2; moving < 40; moving++) {
    expect(shown(surface, (uint64_t)moving, moving % 2, 64), moving % 2 * 255,
           "motion");
    expect(shown(surface, 1, 1, 64), 0, "a still frame beside a moving one");
  }
  for (int other = 40; other < 60; other++) {
    shown(surface, (uint64_t)other, 0, 64);
  }
  expect(shown(surface, 1, 1, 64), 255, "a frame that was out of use for long");
  /* Together these need more than is kept. */
  for (int round = 0; round < 3; round++) {
    for (int large = 100; large < 104; large++) {
      expect(shown(surface, (uint64_t)large, 1, 700), 255, "large frames");
    }
  }
  expect(shown(surface, 200, 0, 1400) + shown(surface, 200, 1, 1400), 255,
         "a frame too large to keep");
  three_surface_destroy(surface);
  puts("still 3D frames: passed");
  return 0;
}
