/* Full-resolution tiling regression. Run with tests/gpu_texture_test.py. */
#include "platform/gpu/internal.h"
#include "platform/gpu/renderer.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cap, allocated, deleted, uploads, fail_upload;
static GLint real_limit;
void __real_glGetIntegerv(GLenum, GLint *);

void __wrap_glGetIntegerv(GLenum name, GLint *value) {
  __real_glGetIntegerv(name, value);
  if (cap && (name == GL_MAX_TEXTURE_SIZE || name == GL_MAX_RENDERBUFFER_SIZE)) {
    *value = cap;
  }
}

void __real_glTexImage2D(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum,
                         const void *);

void __wrap_glTexImage2D(GLenum t, GLint level, GLint internal, GLsizei w, GLsizei h,
                         GLint border, GLenum format, GLenum type, const void *p) {
  assert(w <= (cap ? cap : real_limit) && h <= (cap ? cap : real_limit));
  allocated++;
  if (fail_upload) {
    fail_upload = 0;
    w = -1;
  }
  __real_glTexImage2D(t, level, internal, w, h, border, format, type, p);
}

void __real_glDeleteTextures(GLsizei, const GLuint *);

void __wrap_glDeleteTextures(GLsizei count, const GLuint *ids) {
  for (int i = 0; i < count; i++) {
    deleted += ids[i] != 0;
  }
  __real_glDeleteTextures(count, ids);
}

void __real_glBufferData(GLenum, GLsizeiptr, const void *, GLenum);

void __wrap_glBufferData(GLenum t, GLsizeiptr n, const void *p, GLenum usage) {
  uploads++;
  __real_glBufferData(t, n, p, usage);
}

enum { EDGE = 128, BYTES = EDGE * EDGE * 4 };

/* Its scenes have no images of their own, only pixels. */
void gpu_image_retain(GpuImage *image) {
  image->references++;
}

void gpu_image_release(GpuImage *image) {
  image->references--;
}

static uint64_t scene_id;

static int buffer_age(void *u) {
  (void)u;
  return 1;
}

static GpuRenderer *renderer(int limit) {
  cap = limit;
  char error[512];
  GpuRenderHost host = {.buffer_age = buffer_age};
  GpuRenderer *r = gpu_renderer_create(&host, error, sizeof error);
  if (!r) {
    fprintf(stderr, "create: %s\n", error);
    abort();
  }
  return r;
}

static void draw(GpuRenderer *r, GpuScene *s, unsigned char *out, int force) {
  int result = gpu_renderer_draw(r, s, 0, force);
  if (result < 0) {
    fprintf(stderr, "draw: %s\n", gpu_renderer_error(r));
    abort();
  }
  glReadPixels(0, 0, EDGE, EDGE, GL_RGBA, GL_UNSIGNED_BYTE, out);
  assert(glGetError() == GL_NO_ERROR);
}

static void compare(const unsigned char *a, const unsigned char *b) {
  int worst = 0;
  for (int i = 0; i < BYTES; i++) {
    int delta = abs(a[i] - b[i]);
    if (delta > worst) {
      worst = delta;
    }
    if (delta > 3) {
      fprintf(stderr, "pixel %d,%d channel %d: tiled %u reference %u\n", (i / 4) % EDGE,
              (i / 4) / EDGE, i % 4, a[i], b[i]);
      abort();
    }
  }
  printf("  pixels within %d/255\n", worst);
}

static void quad(GpuVertex *v, float u0, float v0, float u1, float v1, int mode,
                 int reverse, int clipped) {
  static const int x[] = {0, 1, 0, 0, 1, 1}, y[] = {0, 0, 1, 1, 0, 1};
  for (int i = 0; i < 6; i++) {
    float px = 12.25f + x[i] * 99.5f, py = 10.5f + y[i] * 101;
    v[i] = (GpuVertex){.position = {px + (clipped ? .08f * py : 0), py},
                       .local = {px, py},
                       .uv = {x[i] == reverse ? u0 : u1, y[i] ? v1 : v0},
                       .color = {mode ? .7f : 0, mode ? .35f : .2f, .1f, .7f},
                       .box = {12.25f, 10.5f, 99.5f, 101},
                       .params = {clipped ? 12 : 0, 0, mode, 0}};
  }
}

static unsigned char *pixels(int w, int h, int mask, int ox, int oy) {
  int channels = mask ? 1 : 4;
  unsigned char *p = malloc((size_t)w * h * channels);
  assert(p);
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      unsigned char *v = p + ((size_t)y * w + x) * channels;
      v[0] = ((x + ox) * 31 + (y + oy) * 17) % 127;
      if (!mask) {
        v[1] = ((x + ox) * 7 + (y + oy) * 29) % 127;
        v[2] = ((x + ox) * 13 + (y + oy) * 11) % 127;
        v[3] = 128;
      }
    }
  }
  return p;
}

/* Explicit scenes exercise the renderer independently of platform text capture.
 * Two overlapping, oppositely mapped quads and a solid share one batch. */
static void run_case(int w, int h, int mask, int clipped, int limit, int crop_axis) {
  printf("case %dx%d mask=%d clip=%d cap=%d crop=%d\n", w, h, mask, clipped, limit,
         crop_axis);
  unsigned char expected[BYTES], actual[BYTES], repaired[BYTES];
  int origin = limit - 80;
  int rw = crop_axis == 1 ? 98 : w, rh = crop_axis == 2 ? 98 : h;
  GpuTexture texture = {.pixels = pixels(w, h, mask, 0, 0),
                        .width = w,
                        .height = h,
                        .mask = mask,
                        .id = 123};
  GpuImage image = {.pixels = texture.pixels, .width = w, .height = h, .mask = mask};
  if (mask) {
    texture.image = &image;
  }
  GpuTexture reference = {.pixels =
                              pixels(rw, rh, mask, crop_axis == 1 ? origin - 1 : 0,
                                     crop_axis == 2 ? origin - 1 : 0),
                          .width = rw,
                          .height = rh,
                          .mask = mask};
  GpuVertex v[18];
  GpuQuad quads[3] = {0};
  GpuClip clip;
  GpuBatch batch = {.kind = GPU_DRAW,
                    .clips = &clip,
                    .texture = 0,
                    .count = 18,
                    .simple = !clipped,
                    .extent = {0, 0, EDGE, EDGE}};
  if (clipped) {
    batch.clip_count = 1;
    batch.clips[0] = (GpuClip){
        .inverse = {1, .15f, -.1f, 1, 0, 0}, .box = {20, 20, 82, 82}, .radius = 17};
  }
  GpuScene s = {.id = ++scene_id,
                .width = EDGE,
                .height = EDGE,
                .background = {.1f, .05f, .15f, 1},
                .vertices = v,
                .vertex_count = 18,
                .quads = quads,
                .batches = &batch,
                .batch_count = 1,
                .textures = &reference,
                .texture_count = 1};
  for (int i = 0; i < 3; i++) {
    quad(v + i * 6,
         crop_axis == 1 ? 1.f / rw
         : clipped == 2 ? -.2f
                        : 0,
         crop_axis == 2 ? 1.f / rh
         : clipped == 2 ? -.15f
                        : 0,
         crop_axis == 1 ? 97.f / rw
         : clipped == 2 ? 1.2f
                        : 1,
         crop_axis == 2 ? 97.f / rh
         : clipped == 2 ? 1.15f
                        : 1,
         i == 1 ? 0
         : mask ? 2
                : 1,
         i == 2, clipped);
    quads[i] = (GpuQuad){.key = i + 1, .bounds = {0, 0, EDGE, EDGE}};
  }
  GpuRenderer *ref = renderer(0);
  draw(ref, &s, expected, 1);
  gpu_renderer_destroy(ref);
  if (crop_axis) {
    for (int i = 0; i < 3; i++) {
      quad(v + i * 6, crop_axis == 1 ? origin / (float)w : 0,
           crop_axis == 2 ? origin / (float)h : 0,
           crop_axis == 1 ? (origin + 96) / (float)w : 1,
           crop_axis == 2 ? (origin + 96) / (float)h : 1,
           i == 1 ? 0
           : mask ? 2
                  : 1,
           i == 2, clipped);
    }
  }
  s.textures = &texture;
  GpuRenderer *tiled = renderer(limit == real_limit ? 0 : limit);
  /* Both a whole texture and a partially uploaded tile set must be retryable. */
  if ((w == 63 || w == 137) && !mask && !clipped) {
    fail_upload = 1;
    assert(gpu_renderer_draw(tiled, &s, 0, 1) == -1);
    assert(strstr(gpu_renderer_error(tiled), "texture upload failed"));
  }
  draw(tiled, &s, actual, 1);
  compare(actual, expected);
  int before = allocated, vertex_uploads = uploads;
  draw(tiled, &s, repaired, 1);
  assert(allocated == before && uploads == vertex_uploads);
  compare(repaired, expected);
  /* A new scene reuses all tiles; partial damage must retain pixels outside it. */
  s.id = ++scene_id;
  quads[0].key += 100;
  quads[0].bounds[2] = quads[0].bounds[3] = 64;
  draw(tiled, &s, repaired, 0);
  assert(allocated == before);
  compare(repaired, expected);
  /* An image that left the scene stays while two windows of pixels hold it, so the way
   * back to it uploads nothing. A larger one retires every old tile. */
  int live = allocated - deleted;
  int kept = (size_t)w * h * (mask ? 1 : 4) <= 2 * BYTES;
  texture.id++;
  s.id = ++scene_id;
  draw(tiled, &s, repaired, 1);
  assert(allocated == before + live && allocated - deleted == (kept ? 2 * live : live));
  compare(repaired, expected);
  before = allocated;
  texture.id--;
  s.id = ++scene_id;
  draw(tiled, &s, repaired, 1);
  assert(allocated == (kept ? before : before + live));
  compare(repaired, expected);
  for (int i = 0; i < 80; i++) {
    texture.id += 2;
    s.id = ++scene_id;
    draw(tiled, &s, repaired, 1);
  }
  assert(allocated - deleted <= 65 * live);
  assert((size_t)((allocated - deleted) / live - 1) * w * h * (mask ? 1 : 4) <=
         2 * BYTES);
  gpu_renderer_trim(tiled);
  assert(allocated - deleted == live);
  draw(tiled, &s, repaired, 1);
  compare(repaired, expected);
  gpu_renderer_destroy(tiled);
  assert(allocated == deleted);
  free(texture.pixels);
  free(reference.pixels);
  printf("passed %dx%d %s %s limit=%d\n", w, h, mask ? "mask" : "RGBA",
         clipped ? "rounded/transformed clip" : "simple", limit);
}

int main(void) {
  setvbuf(stdout, NULL, _IONBF, 0);
  EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
#ifdef ZIRAN_GL_CORE
  assert(eglInitialize(d, NULL, NULL) && eglBindAPI(EGL_OPENGL_API));
  EGLint api = EGL_OPENGL_BIT;
  EGLint ca[] = {EGL_CONTEXT_MAJOR_VERSION,
                 4,
                 EGL_CONTEXT_MINOR_VERSION,
                 1,
                 EGL_CONTEXT_OPENGL_PROFILE_MASK,
                 EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
                 EGL_NONE};
#else
  assert(eglInitialize(d, NULL, NULL) && eglBindAPI(EGL_OPENGL_ES_API));
  EGLint api = EGL_OPENGL_ES3_BIT;
  EGLint ca[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
#endif
  EGLint attrs[] = {EGL_SURFACE_TYPE,
                    EGL_PBUFFER_BIT,
                    EGL_RENDERABLE_TYPE,
                    api,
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
  assert(eglChooseConfig(d, attrs, &config, 1, &count) && count);
  EGLint sa[] = {EGL_WIDTH, EDGE, EGL_HEIGHT, EDGE, EGL_NONE};
  EGLContext c = eglCreateContext(d, config, EGL_NO_CONTEXT, ca);
  EGLSurface surface = eglCreatePbufferSurface(d, config, sa);
  assert(eglMakeCurrent(d, surface, surface, c));
  glGetIntegerv(GL_MAX_TEXTURE_SIZE, &real_limit);
  printf("GL %s / %s; real texture limit %d\n", glGetString(GL_VERSION),
         glGetString(GL_RENDERER), real_limit);
  for (int mask = 0; mask <= 1; mask++) {
    for (int clip = 0; clip <= 1; clip++) {
      run_case(63, 64, mask, clip, 64, 0);
      run_case(65, 17, mask, clip, 64, 0);
      run_case(17, 65, mask, clip, 64, 0);
      run_case(137, 149, mask, clip, 64, 0);
      run_case(real_limit + 17, 17, mask, clip, real_limit, 1);
      run_case(17, real_limit + 17, mask, clip, real_limit, 2);
    }
  }
  run_case(137, 149, 0, 2, 64, 0);
  run_case(137, 149, 1, 2, 64, 0);
  /* Moto Diary's 80 wrapped lines plus 13 breaks at a 48px raster line height.
   * This is the shared mask submission, not a claim of Android/device testing. */
  if (real_limit >= 4096) {
    run_case(347, (80 + 13) * 48, 1, 1, 4096, 2);
  }
  eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroySurface(d, surface);
  eglDestroyContext(d, c);
  eglTerminate(d);
  puts("gpu_texture_test: passed real-limit tiling, filtering, clipping, paint order, "
       "damage and lifetime");
  return 0;
}
