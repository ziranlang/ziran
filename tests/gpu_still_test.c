/* A 3D frame that is drawn again comes from its last picture, and a texture that is
 * uploaded in parts looks like one uploaded at once. */
#include "../modules/three/surface.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static GLuint target, color;
static int buffers, reads;

void __real_glGenRenderbuffers(GLsizei, GLuint *);

void __wrap_glGenRenderbuffers(GLsizei count, GLuint *names) {
  buffers += count;
  __real_glGenRenderbuffers(count, names);
}

void __real_glReadPixels(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);

void __wrap_glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum format,
                         GLenum type, void *pixels) {
  reads++;
  __real_glReadPixels(x, y, w, h, format, type, pixels);
}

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
  int before = reads;
  three_surface_draw_frame(surface, &scene, serial, target, size, size);
  if (before != reads) {
    fprintf(stderr, "compositing a 3D frame read pixels back to the CPU\n");
    exit(1);
  }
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

enum { TEXTURE_W = 1024, TEXTURE_H = 517, VIEW = 200 };

/* Every row and column has colors of its own. */
static unsigned char *gradient(const AppImage *image, int *w, int *h) {
  (void)image;
  unsigned char *rgba = malloc(TEXTURE_W * TEXTURE_H * 4);
  for (int y = 0; y < TEXTURE_H; y++) {
    for (int x = 0; x < TEXTURE_W; x++) {
      unsigned char *p = rgba + ((size_t)y * TEXTURE_W + x) * 4;
      p[0] = (unsigned char)(x / 4);
      p[1] = (unsigned char)(y / 3);
      p[2] = (unsigned char)(x * y);
      p[3] = 255;
    }
  }
  *w = TEXTURE_W;
  *h = TEXTURE_H;
  return rgba;
}

/* Link in the share group, then destroy the compiler context before drawing.
 * The display context must still see every linked program and uniform. */
static void prepare(ThreeSurface *surface, const Scene3d *scene) {
  EGLDisplay display = eglGetCurrentDisplay();
  EGLContext parent = eglGetCurrentContext();
  EGLConfig config;
  EGLint id, count;
  const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  unsigned mask = three_surface_missing_programs(surface, scene);
  if (!mask || !eglQueryContext(display, parent, EGL_CONFIG_ID, &id) ||
      !eglChooseConfig(display, (EGLint[]){EGL_CONFIG_ID, id, EGL_NONE}, &config, 1,
                       &count) ||
      !count) {
    exit(1);
  }
  EGLContext compiler = eglCreateContext(display, config, parent, version);
  if (!compiler || !eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, compiler)) {
    exit(1);
  }
  ThreePrograms *programs = three_programs_compile(mask);
  glFlush();
  if (!eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, parent) ||
      !eglDestroyContext(display, compiler)) {
    exit(1);
  }
  three_surface_take_programs(surface, programs);
  if (three_surface_missing_programs(surface, scene)) {
    fprintf(stderr, "the drawing context did not take the shared program\n");
    exit(1);
  }
}

static void textured(unsigned char *pixels, int in_parts, int srgb) {
  static const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  float positions[] = {-1, -1, 0, 1, -1, 0, 1, 1, 0, -1, -1, 0, 1, 1, 0, -1, 1, 0};
  float uvs[] = {0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1};
  Scene3dGeometry quad = {
      .positions = positions, .uvs = uvs, .vertex_count = 6, .key = 1};
  Scene3dMaterial material = {.kind = Scene3dMaterialBasic,
                              .color = {1, 1, 1},
                              .opacity = 1,
                              .side = 2,
                              .has_map = 1};
  material.map.resource = -7;
  material.map.bytes = (const unsigned char *)"picture";
  material.map.length = 7;
  Scene3dDraw draw = {.geometry = &quad, .material = &material, .tint = {1, 1, 1}};
  draw.primitive = Scene3dTriangles;
  Scene3d scene = {.width = VIEW, .height = VIEW, .draws = &draw, .draw_count = 1};
  scene.output_srgb = srgb;
  scene.orthographic = 1;
  memcpy(draw.world, identity, sizeof identity);
  memcpy(scene.view, identity, sizeof identity);
  memcpy(scene.projection, identity, sizeof identity);
  memcpy(scene.camera_world, identity, sizeof identity);
  ThreeSurface *surface = three_surface_create(gradient);
  if (in_parts) {
    prepare(surface, &scene);
    int steps = 0;
    while (!three_surface_ready(surface, &scene)) {
      steps += three_surface_step(surface);
    }
    /* 517 rows of 4 KB in strips of 512 KB, then the smaller sizes. */
    if (steps != 6 || three_surface_step(surface)) {
      fprintf(stderr, "texture in %d parts instead of 6\n", steps);
      exit(1);
    }
  }
  three_surface_draw(surface, &scene);
  memcpy(pixels, three_surface_pixels(surface), VIEW * VIEW * 4);
  three_surface_destroy(surface);
}

static void check_parts(int srgb) {
  static unsigned char once[VIEW * VIEW * 4], parts[VIEW * VIEW * 4];
  textured(once, 0, srgb);
  textured(parts, 1, srgb);
  if (memcmp(once, parts, sizeof once) || glGetError()) {
    fprintf(stderr, "a texture in parts looks different\n");
    exit(1);
  }
  /* Bottom row first, and the picture is not upside down. */
  const unsigned char *low = once + (VIEW * 10 + 100) * 4;
  const unsigned char *high = once + (VIEW * 90 + 100) * 4;
  if (once[(VIEW * 100 + 190) * 4] < once[(VIEW * 100 + 10) * 4] + 100 ||
      low[1] < high[1] + 30) {
    fprintf(stderr, "a texture is drawn wrongly: %d %d, %d %d\n",
            once[(VIEW * 100 + 10) * 4], once[(VIEW * 100 + 190) * 4], low[1], high[1]);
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
  buffers = 0;
  expect(shown(surface, 1, 1, 64), 255, "first picture");
  if (buffers != 2) {
    fprintf(stderr, "expected only sample color and depth, got %d buffers\n", buffers);
    return 1;
  }
  /* Switch between a compositor target and explicit pixels at the same size
   * and after a resize. Each private resolve buffer must be created once. */
  Scene3d scene = {.width = 64, .height = 64, .has_background = 1};
  for (int size = 64; size >= 32; size /= 2) {
    if (size == 32) {
      buffers = 0;
      expect(shown(surface, 90, 1, size), 255, "resized compositor");
      if (buffers != 2) {
        return 1;
      }
    }
    scene.width = scene.height = size;
    for (int pass = 0; pass < 2; pass++) {
      scene.background[0] = pass;
      three_surface_draw(surface, &scene);
      expect(three_surface_pixels(surface)[0], pass * 255, "private resolve");
      if (buffers != 3 || glGetError() != GL_NO_ERROR) {
        fprintf(stderr, "private resolve failed or was allocated twice\n");
        return 1;
      }
    }
  }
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
  check_parts(0);
  check_parts(1);
  puts("still 3D frames and textures in parts: passed");
  return 0;
}
