#include "ui/glide.h"
#include "platform/gpu/renderer.h"
#include "platform/gpu/three_snapshot.h"
#include "platform/gpu/internal.h"
#include "platform/gpu/pace.h"
#include "ui/css/background.h"
#include "ui/css/border.h"
#include "ui/css/border_types.h"
#include "ui/css/gradient.h"
#include "ui/masks.h"
#include "ui/radial_gauge.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <assert.h>
#include <fenv.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int draws, uploads, textures, deleted, retained, released, three_draws,
    three_width;
static int sorts, delete_calls, immutable_textures;
static GLsizeiptr vertex_bytes;
static GLintptr vertex_offset;
void __real_qsort(void *, size_t, size_t, int (*)(const void *, const void *));

void __wrap_qsort(void *base, size_t count, size_t size,
                  int (*compare)(const void *, const void *)) {
  sorts++;
  __real_qsort(base, count, size, compare);
}

static int uniform_writes;
void __real_glUniform4fv(GLint, GLsizei, const GLfloat *);

void __wrap_glUniform4fv(GLint location, GLsizei count, const GLfloat *values) {
  uniform_writes++;
  __real_glUniform4fv(location, count, values);
}

void __real_glDrawArrays(GLenum, GLint, GLsizei);

void __wrap_glDrawArrays(GLenum m, GLint f, GLsizei n) {
  draws++;
  __real_glDrawArrays(m, f, n);
}

void __real_glBufferData(GLenum, GLsizeiptr, const void *, GLenum);

void __wrap_glBufferData(GLenum t, GLsizeiptr n, const void *p, GLenum u) {
  uploads++;
  if (t == GL_ARRAY_BUFFER) {
    vertex_bytes = n;
    vertex_offset = 0;
  }
  __real_glBufferData(t, n, p, u);
}

void __real_glBufferSubData(GLenum, GLintptr, GLsizeiptr, const void *);

void __wrap_glBufferSubData(GLenum t, GLintptr offset, GLsizeiptr n, const void *p) {
  if (t == GL_ARRAY_BUFFER) {
    vertex_bytes = n;
    vertex_offset = offset;
  }
  __real_glBufferSubData(t, offset, n, p);
}

void __real_glTexStorage2D(GLenum, GLsizei, GLenum, GLsizei, GLsizei);

void __wrap_glTexStorage2D(GLenum target, GLsizei levels, GLenum format, GLsizei w,
                           GLsizei h) {
  assert(levels == 1 && format == GL_RGBA8);
  textures++;
  immutable_textures++;
  __real_glTexStorage2D(target, levels, format, w, h);
}

void __real_glTexImage2D(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum,
                         const void *);

void __wrap_glTexImage2D(GLenum t, GLint l, GLint i, GLsizei w, GLsizei h, GLint b,
                         GLenum f, GLenum y, const void *p) {
  textures++;
  __real_glTexImage2D(t, l, i, w, h, b, f, y, p);
}

static int scissor[4], age;

void __real_glScissor(GLint, GLint, GLsizei, GLsizei);

void __wrap_glScissor(GLint x, GLint y, GLsizei w, GLsizei h) {
  scissor[0] = x;
  scissor[1] = y;
  scissor[2] = w;
  scissor[3] = h;
  __real_glScissor(x, y, w, h);
}

void __real_glDeleteTextures(GLsizei, const GLuint *);

void __wrap_glDeleteTextures(GLsizei n, const GLuint *ids) {
  delete_calls++;
  for (GLsizei i = 0; i < n; i++) {
    deleted += ids[i] != 0;
  }
  __real_glDeleteTextures(n, ids);
}

static int text(void *u, GpuBuilder *b, const AppText *t) {
  (void)u;
  assert(!strcmp(t->text, "owned"));
  unsigned char mask[64];
  memset(mask, 255, sizeof mask);
  GpuPixels p = {mask, 8, 8, 8, 1};
  return gpu_builder_glyph(b, &p, 50, 5, 0xffffff) &&
         gpu_builder_glyph(b, &p, 58, 5, 0xffffff);
}

static int image(void *u, GpuBuilder *b, const AppImage *im) {
  (void)u;
  unsigned char pixels[16];
  for (int i = 0; i < 4; i++) {
    pixels[i * 4] = pixels[i * 4 + 1] = 0;
    pixels[i * 4 + 2] = pixels[i * 4 + 3] = 255;
  }
  GpuPixels p = {pixels, 2, 2, 8, 0};
  return gpu_builder_texture(b, &p, im->x, im->y, im->w, im->h, 0, 0xffffffff);
}

static void *retain(void *u, const AppImage *im) {
  (void)u;
  (void)im;
  retained++;
  int *p = malloc(sizeof *p);
  assert(p);
  *p = 42;
  return p;
}

static void release(void *u, void *p) {
  (void)u;
  assert(*(int *)p == 42);
  released++;
  free(p);
}

static int failing_text(void *u, GpuBuilder *b, const AppText *t) {
  (void)u;
  (void)b;
  (void)t;
  return 0;
}

static int three(void *u, void *p, unsigned fbo, int w, int h) {
  (void)u;
  assert(*(int *)p == 42);
  assert(w == three_width && h == three_width);
  three_draws++;
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glViewport(0, 0, w, h);
  glClearColor(0, 1, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  glEnable(GL_SCISSOR_TEST);
  glScissor(0, 0, 0, 0);
  glDisable(GL_BLEND);
  glUseProgram(0);
  glBindVertexArray(0);
  return 1;
}

static void pixel(int x, int y, int r, int g, int b) {
  unsigned char p[4];
  glReadPixels(x, 127 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
  if (abs(p[0] - r) > 3 || abs(p[1] - g) > 3 || abs(p[2] - b) > 3) {
    fprintf(stderr, "pixel %d,%d: %u %u %u expected %d %d %d\n", x, y, p[0], p[1], p[2],
            r, g, b);
    abort();
  }
}

static void rect(App *a, int x, int y, int w, int h, int radius, unsigned long color) {
  int n = a->nrect++;
  a->rect[n] =
      (AppRect){.x = x, .y = y, .w = w, .h = h, .radius = radius, .color = color};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintRect, .index = n};
}

static const unsigned char encoded[4] = {1, 2, 3, 4}, broken[4] = {9, 9, 9, 9};
static int decodes;

static unsigned char *decode(const AppImage *im, int *w, int *h) {
  assert(im->bytes == encoded || im->bytes == broken);
  decodes++;
  if (im->bytes == broken) {
    return NULL;
  }
  *w = *h = 2;
  unsigned char *p = malloc(16);
  memset(p, 127, 16);
  return p;
}

/* The pixels move to the texture, which stays as long as somebody wants the picture. */
static void picture_test(const Scene3d *original) {
  GpuThreeCache *cache = gpu_three_cache_create(decode);
  int before = decodes, w = 0, h = 0;
  GpuThreeFrame *frame = gpu_three_frame(cache, original);
  AppImage map = gpu_three_frame_scene(frame)->draws[0].material->map;
  unsigned char *pixels = gpu_three_picture_take(&map, &w, &h);
  assert(pixels && w == 2 && h == 2 && pixels[0] == 127);
  free(pixels);
  assert(!gpu_three_picture_take(&map, &w, &h));
  assert(!gpu_three_snapshot_decode(&map, &w, &h));
  GpuThreeFrame *again = gpu_three_frame(cache, original);
  assert(again == frame && decodes == before + 1 && gpu_three_frame_usable(frame));
  gpu_three_frame_release(again);
  /* Kept while shown, whatever the budget, and afterwards as far as it reaches. */
  gpu_three_cache_trim(cache, 0, &frame, 1);
  again = gpu_three_frame(cache, original);
  assert(decodes == before + 1 && gpu_three_picture_wanted(map.bytes));
  gpu_three_frame_release(again);
  gpu_three_frame_release(frame);
  gpu_three_cache_trim(cache, 1000, NULL, 0);
  assert(gpu_three_picture_wanted(map.bytes));
  gpu_three_cache_trim(cache, 0, NULL, 0);
  assert(!gpu_three_picture_wanted(map.bytes));
  gpu_three_picture_gone(map.bytes);
  /* A texture that goes first, as with the graphics context, means another decoding. */
  frame = gpu_three_frame(cache, original);
  assert(decodes == before + 2);
  map = gpu_three_frame_scene(frame)->draws[0].material->map;
  free(gpu_three_picture_take(&map, &w, &h));
  gpu_three_picture_gone(map.bytes);
  assert(!gpu_three_frame_usable(frame));
  again = gpu_three_frame(cache, original);
  assert(again != frame && gpu_three_frame_usable(again) && decodes == before + 3);
  gpu_three_frame_release(again);
  gpu_three_frame_release(frame);
  gpu_three_cache_destroy(cache);
}

/* A still carousel neighbour is captured repeatedly alongside a moving scene.
 * When it starts moving, the first new pose should reuse its existing assets. */
static void neighbour_test(Scene3d still) {
  GpuThreeCache *cache = gpu_three_cache_create(decode);
  int before = decodes;
  GpuThreeFrame *frame = gpu_three_frame(cache, &still);
  assert(frame && decodes == before + 1);
  Scene3dMaterial plain = {0};
  Scene3dGeometry geometry = *still.draws[0].geometry;
  geometry.key++;
  Scene3dDraw sibling = {.geometry = &geometry, .material = &plain};
  Scene3d moving = {.width = 1, .height = 1, .draws = &sibling, .draw_count = 1};
  for (int i = 0; i < 32; i++) {
    sibling.world[12] += 1;
    gpu_three_frame_release(gpu_three_frame(cache, &moving));
    GpuThreeFrame *hit = gpu_three_frame(cache, &still);
    assert(hit == frame);
    gpu_three_frame_release(hit);
  }
  Scene3dDraw pose = still.draws[0];
  pose.world[12] = 1;
  still.draws = &pose;
  still.draw_count = 1;
  GpuThreeFrame *next = gpu_three_frame(cache, &still);
  assert(next && next != frame && decodes == before + 1);
  assert(gpu_three_frame_scene(next)->draws[0].geometry ==
         gpu_three_frame_scene(frame)->draws[0].geometry);
  gpu_three_frame_release(next);
  gpu_three_frame_release(frame);
  /* Stop showing it. Its geometry goes, its picture waits for the next visit. */
  for (int i = 0; i < 32; i++) {
    sibling.world[12] += 1;
    gpu_three_frame_release(gpu_three_frame(cache, &moving));
  }
  next = gpu_three_frame(cache, &still);
  assert(next && decodes == before + 1);
  gpu_three_frame_release(next);
  gpu_three_cache_destroy(cache);
}

/* In a carousel the canvases change places. Each goes on with its own frame. */
static void shown_test(const Scene3d *original) {
  GpuThreeCache *cache = gpu_three_cache_create(decode);
  GpuThreeFrame *frame = gpu_three_frame(cache, original);
  GpuThreeShown shown = {0};
  const uint64_t swipes[][3] = {{1, 2, 3}, {2, 3, 4}, {1, 2, 3}, {0, 0, 2}};
  for (int turn = 0; turn < 4; turn++) {
    for (int i = 0; i < 3; i++) {
      GpuThreeFrame **canvas = gpu_three_shown_next(&shown, swipes[turn][i]);
      int kept = turn && i != (turn == 1 ? 2 : 0) && !(turn == 3 && i == 1);
      assert(canvas && !!*canvas == kept);
      if (!*canvas) {
        *canvas = gpu_three_frame_retain(frame);
      }
    }
    gpu_three_shown_end(&shown);
    assert(shown.count == 3);
  }
  /* Without an id the order counts. */
  assert(*gpu_three_shown_next(&shown, 0) && *gpu_three_shown_next(&shown, 0));
  assert(!*gpu_three_shown_next(&shown, 0));
  shown.next = 0;
  gpu_three_shown_end(&shown);
  assert(!shown.count);
  free(shown.frames);
  free(shown.ids);
  gpu_three_frame_release(frame);
  gpu_three_cache_destroy(cache);
}

static int large_decodes;

static unsigned char *decode_large(const AppImage *image, int *w, int *h) {
  (void)image;
  large_decodes++;
  *w = *h = 1024;
  return calloc(1024 * 1024, 4);
}

/* Pictures nobody shows stay until they fill the allowance, the oldest go first.
 * Another file in the same place, under the same handle, is another picture. */
static void idle_pictures_test(Scene3d scene) {
  GpuThreeCache *cache = gpu_three_cache_create(decode_large);
  unsigned char files[12][4] = {{0}};
  Scene3dMaterial material = {.has_map = 1};
  Scene3dDraw draw = {.geometry = scene.draws[0].geometry, .material = &material};
  scene.draws = &draw;
  scene.draw_count = 1;
#define SHOW(file, times)                                                              \
  for (int turn = 0; turn < (times); turn++) {                                         \
    draw.world[12] += 1;                                                               \
    material.map =                                                                     \
        (AppImage){.bytes = files[file], .length = 4, .resource = -10 - (file)};       \
    gpu_three_frame_release(gpu_three_frame(cache, &scene));                           \
  }
  /* Nine pictures of 5.3 MB fit in 48 MB. */
  for (int i = 0; i < 9; i++) {
    SHOW(i, 1);
  }
  SHOW(9, 32);
  assert(large_decodes == 10);
  SHOW(0, 32);
  assert(large_decodes == 10);
  SHOW(10, 32);
  assert(large_decodes == 11);
  SHOW(1, 1);
  assert(large_decodes == 12);
  SHOW(0, 1);
  assert(large_decodes == 12);
  files[0][3] = 1;
  SHOW(0, 1);
  assert(large_decodes == 13);
#undef SHOW
  gpu_three_cache_destroy(cache);
}

static void snapshot_test(void) {
  float pos[] = {1, 2, 3}, palette[16] = {5};
  Scene3dGeometry geometry = {.positions = pos, .vertex_count = 1, .key = 7};
  Scene3dUniform uniforms[3] = {
      {.name = "texture",
       .type = Scene3dUniformTexture,
       .image = {.bytes = encoded, .length = 4, .resource = 3}},
      {.name = "jointPalette",
       .type = Scene3dUniformTexture,
       .image = {.bytes = (const unsigned char *)palette,
                 .length = sizeof palette,
                 .mime = "application/x-ziran-skin-palette",
                 .resource = -9}},
      {.name = "pending", .type = Scene3dUniformTexture, .image = {.resource = -5}}};
  Scene3dMaterial material = {.has_map = 1,
                              .map = {.bytes = encoded, .length = 4, .resource = 3},
                              .vertex_shader = "void main(){}",
                              .fragment_shader = "void main(){}",
                              .uniforms = uniforms,
                              .uniform_count = 3};
  Scene3dDraw d[2] = {{.geometry = &geometry, .material = &material},
                      {.geometry = &geometry, .material = &material}};
  Scene3d original = {.width = 1, .height = 1, .draws = d, .draw_count = 2};
  assert(!gpu_three_cache_create(NULL));
  GpuThreeCache *cache = gpu_three_cache_create(decode);
  Scene3d *copy = gpu_three_snapshot(cache, &original);
  assert(copy && decodes == 1);
  pos[0] = 99;
  uniforms[0].name = "gone";
  const Scene3dMaterial *m = copy->draws[0].material;
  assert(copy->draws[1].geometry == copy->draws[0].geometry &&
         copy->draws[1].material == m);
  assert(copy->draws[0].geometry->positions[0] == 1);
  assert(!strcmp(m->uniforms[0].name, "texture"));
  assert(m->map.bytes == m->uniforms[0].image.bytes && m->map.resource < 0);
  const AppImage *skin = &m->uniforms[1].image;
  assert(
      skin->bytes != (const unsigned char *)palette && skin->length == sizeof palette &&
      !strcmp(skin->mime, "application/x-ziran-skin-palette") && skin->resource == -9);
  assert(!m->uniforms[2].image.bytes && m->uniforms[2].image.resource == -5);
  int w, h;
  unsigned char *p = gpu_three_snapshot_decode(&m->map, &w, &h);
  assert(p && w == 2 && h == 2 && p[0] == 127);
  free(p);
  palette[0] = 6;
  Scene3d *next = gpu_three_snapshot(cache, &original);
  assert(next && decodes == 1);
  assert(next->draws[0].geometry == copy->draws[0].geometry);
  assert(next->draws[0].material->map.bytes == m->map.bytes);
  assert(next->draws[0].material->map.resource == m->map.resource);
  assert(((const float *)next->draws[0].material->uniforms[1].image.bytes)[0] == 6);
  gpu_three_cache_destroy(cache);
  gpu_three_snapshot_destroy(copy);
  assert(next->draws[0].geometry->positions[0] == 1);
  gpu_three_snapshot_destroy(next);
  cache = gpu_three_cache_create(decode);
  GpuThreeFrame *frame = gpu_three_frame(cache, &original);
  original.dpr = .5f;
  GpuThreeFrame *scaled = gpu_three_frame(cache, &original);
  assert(scaled && scaled != frame && gpu_three_frame_scene(scaled)->dpr == .5f);
  gpu_three_frame_release(scaled);
  original.dpr = 0;
  int decoded = decodes;
  assert(frame && gpu_three_frame(cache, &original) == frame);
  gpu_three_frame_release(frame);
  gpu_three_frame_release(frame);
  d[0].world[12] = 1;
  GpuThreeFrame *moved = gpu_three_frame(cache, &original);
  assert(moved && moved != frame && decodes == decoded);
  d[0].world[12] = 0;
  assert(gpu_three_frame(cache, &original) == frame);
  gpu_three_cache_destroy(cache);
  assert(gpu_three_frame_scene(moved)->draws[0].world[12] == 1);
  assert(gpu_three_frame_scene(frame)->draws[0].world[12] == 0);
  gpu_three_frame_release(moved);
  gpu_three_frame_release(frame);
  picture_test(&original);
  neighbour_test(original);
  shown_test(&original);
  idle_pictures_test(original);
  cache = gpu_three_cache_create(decode);
  /* A canvas is straight RGBA, including translucent lettering. It must
   * never reach the encoded-image callback, even with a bad header. */
  unsigned char canvas[] = {2, 0, 0, 0, 1, 0, 0, 0, 240, 30, 5, 64, 1, 2, 3, 0};
  AppImage saved = material.map;
  material.map = (AppImage){.mime = "image/x-ziran-rgba",
                            .bytes = canvas,
                            .length = sizeof canvas,
                            .resource = 41};
  Scene3d *painted = gpu_three_snapshot(cache, &original);
  assert(painted);
  p = gpu_three_snapshot_decode(&painted->draws[0].material->map, &w, &h);
  assert(p && w == 2 && h == 1 && !memcmp(p, canvas + 8, 8));
  free(p);
  gpu_three_snapshot_destroy(painted);
  material.map.length--;
  assert(!gpu_three_snapshot(cache, &original));
  material.map.length++;
  material.map.resource++;
  canvas[3] = 255;
  assert(!gpu_three_snapshot(cache, &original));
  material.map = saved;
  material.map.bytes = broken;
  assert(!gpu_three_snapshot(cache, &original));
  material.map.resource = -4;
  Scene3d *pending = gpu_three_snapshot(cache, &original);
  assert(pending && !pending->draws[0].material->map.bytes);
  gpu_three_snapshot_destroy(pending);
  gpu_three_cache_destroy(cache);
}

static int shared_image(void *u, GpuBuilder *b, const AppImage *im) {
  (void)u;
  GpuImage *image = (GpuImage *)im->source;
  return gpu_builder_image(b, image, im->x, im->y, im->w, im->h, 0,
                           image->mask ? 0x00ff00ff : 0xffffffff, 0, 0, 1, 1);
}

static GpuScene *image_scene(GpuImage *photo, GpuImage *mask, int count) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  const AppImage images[3] = {{.x = 10, .y = 10, .w = 40, .h = 40, .source = photo},
                              {.x = 60, .y = 10, .w = 20, .h = 20, .source = mask},
                              {.x = 10, .y = 60, .w = 20, .h = 20, .source = photo}};
  for (int i = 0; i < count; i++) {
    a->image[a->nimage++] = images[i];
    a->paint[a->npaint++] = (AppPaint){.kind = PaintImage, .index = i};
  }
  GpuCapture capture = {.image = shared_image};
  char error[128];
  GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
  free(a);
  assert(s);
  return s;
}

static void image_test(GpuRenderer *renderer) {
  enum { W = 720, H = 500 };

  unsigned char *pixels = malloc((size_t)W * H * 4), coverage[16];
  assert(pixels);
  for (size_t i = 0; i < (size_t)W * H; i++) {
    pixels[i * 4] = pixels[i * 4 + 1] = 0;
    pixels[i * 4 + 2] = pixels[i * 4 + 3] = 255;
  }
  memset(coverage, 255, sizeof coverage);
  GpuImage *photo = gpu_image_create(&(GpuPixels){pixels, W, H, (size_t)W * 4, 0});
  GpuImage *mask = gpu_image_create(&(GpuPixels){coverage, 4, 4, 4, 1});
  free(pixels);
  assert(photo && mask && photo->id != mask->id);
  assert(!gpu_image_create(&(GpuPixels){NULL, 4, 4, 4, 1}));
  gpu_renderer_viewport(renderer, 0, 0);
  int before = textures;
  GpuScene *first = image_scene(photo, mask, 3);
  assert(first->texture_count == 2 && photo->references == 2);
  for (size_t i = 0; i < first->texture_count; i++) {
    assert(!first->textures[i].pixels && !first->textures[i].hash);
  }
  assert(gpu_renderer_draw(renderer, first, 0, 0) == 1);
  assert(textures == before + 2);
  pixel(30, 30, 0, 0, 255);
  pixel(20, 70, 0, 0, 255);
  pixel(70, 20, 0, 255, 0);
  pixel(100, 100, 0, 0, 0);
  GpuScene *second = image_scene(photo, mask, 3);
  /* An unchanged set should skip even pixel unpack setup. */
  glPixelStorei(GL_UNPACK_ALIGNMENT, 8);
  assert(gpu_renderer_draw(renderer, second, 0, 0) == 1);
  GLint alignment;
  glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
  assert(alignment == 8);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  assert(textures == before + 2 && !second->textures[0].hash);
  /* The same two textures in a different order must change both slots. */
  GpuScene *reversed = image_scene(mask, photo, 3);
  assert(gpu_renderer_draw(renderer, reversed, 0, 0) == 1);
  pixel(30, 30, 0, 255, 0);
  pixel(70, 20, 0, 0, 255);
  assert(textures == before + 2);
  gpu_scene_destroy(reversed);
  gpu_scene_destroy(first);
  assert(photo->references == 2 && mask->references == 2);
  int removed = deleted;
  GpuScene *without = image_scene(photo, mask, 0);
  assert(gpu_renderer_draw(renderer, without, 0, 0) == 1);
  /* The mask waits for a return; the photo is larger than two windows. */
  assert(deleted == removed + 1);
  gpu_scene_destroy(second);
  gpu_scene_destroy(without);
  assert(photo->references == 1 && mask->references == 1);
  gpu_image_release(photo);
  gpu_image_release(mask);
  gpu_renderer_forget(renderer);
}

static GpuImage *plain(int r, int g, int b) {
  unsigned char pixels[8 * 8 * 4];
  for (int i = 0; i < 64; i++) {
    unsigned char p[4] = {(unsigned char)r, (unsigned char)g, (unsigned char)b, 255};
    memcpy(pixels + i * 4, p, 4);
  }
  GpuImage *made = gpu_image_create(&(GpuPixels){pixels, 8, 8, 32, 0});
  assert(made && gpu_image_usable(made));
  return made;
}

static GpuImage *strip[4];
static float distances[4];

static int strip_image(void *u, GpuBuilder *b, const AppImage *im) {
  (void)u;
  int i = im->resource;
  distances[i] = gpu_builder_distance(b, im->x, im->y, im->w, im->h);
  return !strip[i] || gpu_builder_image(b, strip[i], im->x, im->y, im->w, im->h, 0,
                                        0xffffffff, 0, 0, 1, 1);
}

/* COUNT places for the pictures of WHICH, side by side. */
static GpuScene *strip_scene(const int *which, int count) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  for (int i = 0; i < count; i++) {
    a->image[i] = (AppImage){.bytes = encoded,
                             .resource = which[i],
                             .x = 10 + 30 * i,
                             .y = 10,
                             .w = 20,
                             .h = 20};
    a->paint[a->npaint++] = (AppPaint){.kind = PaintImage, .index = i};
  }
  a->nimage = count;
  char error[128];
  GpuScene *s =
      gpu_scene_capture(a, &(GpuCapture){.image = strip_image}, error, sizeof error);
  free(a);
  assert(s);
  return s;
}

/* Changing textures under one circular viewport must not resend its
 * uniforms. Moving the viewport changes only the origin column. */
static void shared_clip_test(void) {
  char error[128];
  App *a = calloc(1, sizeof *a);
  GpuRenderer *renderer = gpu_renderer_create(NULL, error, sizeof error);
  assert(a && renderer);
  a->w = a->h = 128;
  a->bg = 0x0000ff;
  for (int i = 0; i < 4; i++) {
    strip[i] = plain(255, 60 * i, 0);
    a->image[a->nimage++] = (AppImage){
        .bytes = encoded, .resource = i, .x = 32 * i, .y = 0, .w = 32, .h = 128};
    a->paint[a->npaint++] = (AppPaint){
        .kind = PaintImage,
        .index = i,
        .shape_count = 1,
        .shape = {.kind = APP_SHAPE_CIRCLE, .x = 4, .y = 8, .w = 112, .h = 112}};
  }
  uniform_writes = 0;
  for (int step = 0; step < 2; step++) {
    GpuScene *s =
        gpu_scene_capture(a, &(GpuCapture){.image = strip_image}, error, sizeof error);
    assert(s && s->batch_count == 4);
    assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
    /* Two gamma, two tile uniforms, three clip columns, then just one. */
    assert(uniform_writes == 7 + step);
    pixel(8, 64, step ? 0 : 255, 0, step ? 255 : 0);
    pixel(70, 64, 255, 120, 0);
    gpu_scene_destroy(s);
    for (int i = 0; i < 4; i++) {
      a->paint[i].shape.x += 8;
    }
  }
  gpu_renderer_destroy(renderer);
  for (int i = 0; i < 4; i++) {
    gpu_image_release(strip[i]);
    strip[i] = NULL;
  }
  free(a);
}

/* All three rows belong to the same slide, but only one is inside its clip.
 * The other two are still on screen geometrically. A reveal must upload the
 * new row before drawing and a reversal can reuse the row already drawn. */
static void sliding_images_test(void) {
  char error[128];
  GpuRenderer *renderer = gpu_renderer_create(NULL, error, sizeof error);
  App *a = calloc(1, sizeof *a);
  assert(renderer && a);
  a->w = a->h = 128;
  strip[0] = plain(255, 0, 0);
  strip[1] = plain(0, 255, 0);
  strip[2] = plain(0, 0, 255);
  AppPose poses[4];
  const int rows[] = {1, 2, 1, 0}, expected[] = {1, 2, 2, 3};
  for (int i = 0; i < 4; i++) {
    poses[i] = (AppPose){.time = 100 + i * 20,
                         .transform = {1, 0, 0, 1, 0, 32 * (1 - rows[i])},
                         .opacity = 1};
  }
  AppSlide slide = {.from = 0,
                    .to = 3,
                    .port = {8, 46, 32, 32},
                    .count = 4,
                    .pose = poses,
                    .follow = {.down = 1}};
  AppAhead ahead = {.time = 100, .slides = 1, .slide = &slide};
  a->ahead = &ahead;
  for (int i = 0; i < 3; i++) {
    /* The last image keeps its CPU copy even after the reveal. */
    if (i != 2) {
      gpu_image_renewable(strip[i]);
    }
    a->image[a->nimage++] = (AppImage){
        .bytes = encoded, .resource = i, .x = 12, .y = 18 + 32 * i, .w = 24, .h = 24};
    a->paint[a->npaint++] =
        (AppPaint){.kind = PaintImage, .index = i, .clipped = 1, .clip = slide.port};
  }
  /* An idle refresh can retain clipped rows between gestures. The first
   * moving capture should reuse the one row the refresh already showed. */
  a->ahead = NULL;
  int before = textures;
  GpuScene *idle =
      gpu_scene_capture(a, &(GpuCapture){.image = strip_image}, error, sizeof error);
  assert(idle && !idle->motion_count && idle->texture_count == 3);
  assert(gpu_renderer_draw(renderer, idle, 0, 0) == 1);
  assert(textures == before + 1 && strip[0]->pixels && !strip[1]->pixels &&
         strip[2]->pixels);
  pixel(24, 62, 0, 255, 0);
  gpu_scene_destroy(idle);
  a->ahead = &ahead;
  GpuScene *s =
      gpu_scene_capture(a, &(GpuCapture){.image = strip_image}, error, sizeof error);
  assert(s && s->texture_count == 3 && s->motion_count == 1);
  for (int i = 0; i < 4; i++) {
    if (i) {
      assert(gpu_scene_move(s, poses[i].time, NULL));
    }
    int start = draws;
    assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
    assert(draws == start + 1);
    assert(vertex_bytes == 6 * sizeof(GpuVertex));
    int row = rows[i];
    pixel(24, 62, row == 0 ? 255 : 0, row == 1 ? 255 : 0, row == 2 ? 255 : 0);
    assert(textures - before == expected[i]);
    assert(!!strip[row]->pixels == (row == 2) && gpu_scene_usable(s));
  }
  gpu_scene_destroy(s);
  /* A new capture replaces a hidden image. Explicit warm draws should
   * prepare it even when the same scene has already appeared on screen. */
  gpu_image_release(strip[0]);
  strip[0] = plain(255, 255, 0);
  gpu_image_renewable(strip[0]);
  s = gpu_scene_capture(a, &(GpuCapture){.image = strip_image}, error, sizeof error);
  assert(s && gpu_renderer_draw(renderer, s, 0, 0) == 1);
  assert(strip[0]->pixels && textures == before + 3);
  assert(gpu_renderer_warm(renderer, s) == 1 && !strip[0]->pixels);
  assert(vertex_bytes == 18 * sizeof(GpuVertex));
  before = textures;
  assert(gpu_scene_move(s, poses[3].time, NULL));
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1 && textures == before);
  pixel(24, 62, 255, 255, 0);
  gpu_scene_destroy(s);
  /* At a smaller output scale the clip's softened edge covers more layout
   * units. Recheck the same capture when resizing the viewport. */
  gpu_image_release(strip[0]);
  strip[0] = plain(0, 255, 255);
  gpu_image_renewable(strip[0]);
  a->image[0].y += 2;
  s = gpu_scene_capture(a, &(GpuCapture){.image = strip_image}, error, sizeof error);
  free(a);
  assert(s && gpu_renderer_draw(renderer, s, 0, 0) == 1 && strip[0]->pixels);
  gpu_renderer_viewport(renderer, 32, 32);
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1 && !strip[0]->pixels);
  gpu_scene_destroy(s);
  gpu_renderer_destroy(renderer);
  for (int i = 0; i < 3; i++) {
    gpu_image_release(strip[i]);
    strip[i] = NULL;
  }
}

static int grid_image(void *user, GpuBuilder *b, const AppImage *im) {
  GpuImage **images = user;
  return gpu_builder_image(b, images[im->resource], im->x, im->y, im->w, im->h, 0,
                           0xffffffff, 0, 0, 1, 1);
}

/* Draw each image twice, with more images than texture buckets. The second
 * pass must reuse every texture, even across collisions and scene recycling. */
static void grid_texture_test(void) {
  enum { Count = 513, Columns = 40, Side = 3 };

  char error[128];
  GpuRenderer *renderer = gpu_renderer_create(NULL, error, sizeof error);
  App *a = calloc(1, sizeof *a);
  GpuImage *images[Count];
  assert(a && renderer);
  a->w = a->h = 128;
  for (int i = 0; i < Count; i++) {
    images[i] = plain(i % 256, 80 * (i / 256), 0);
    gpu_image_renewable(images[i]);
  }
  for (int i = 0; i < 2 * Count; i++) {
    a->image[a->nimage++] = (AppImage){.bytes = encoded,
                                       .x = Side * (i % Columns),
                                       .y = Side * (i / Columns),
                                       .w = Side,
                                       .h = Side};
    a->paint[a->npaint++] = (AppPaint){.kind = PaintImage, .index = i};
  }
  GpuCapture capture = {.user = images, .image = grid_image};
  /* The host may have left strided unpack state on this context. */
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 7);
  glPixelStorei(GL_UNPACK_SKIP_ROWS, 2);
  glPixelStorei(GL_UNPACK_SKIP_PIXELS, 1);
  int before = textures;
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < 2 * Count; i++) {
      a->image[i].resource = pass ? Count - 1 - i % Count : i % Count;
    }
    GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
    assert(s && s->texture_count == (size_t)Count && s->batch_count == 2u * Count);
    for (int i = 0; i < 2 * Count; i++) {
      assert(s->textures[s->batches[i].texture].image == images[a->image[i].resource]);
    }
    assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
    assert(textures - before == Count);
    for (int i = 0; i < Count; i += 256) {
      int index = a->image[i].resource;
      pixel(Side * (i % Columns) + 1, Side * (i / Columns) + 1, index % 256,
            80 * (index / 256), 0);
    }
    gpu_scene_destroy(s);
  }
  /* Drop a grid in one update. The final batch has just one name. */
  for (int i = 0; i < Count; i++) {
    assert(images[i]->references == 2);
    gpu_image_release(images[i]);
  }
  a->npaint = a->nimage = 0;
  GpuScene *empty = gpu_scene_capture(a, &capture, error, sizeof error);
  int removed = deleted, calls = delete_calls;
  assert(empty && gpu_renderer_draw(renderer, empty, 0, 0) == 1);
  assert(deleted - removed == Count && delete_calls - calls < Count);
  gpu_scene_destroy(empty);
  gpu_renderer_destroy(renderer);
  free(a);
}

/* A moving grid can prepare empty storage without transferring even one
 * clipped image. The next reveal must fill it before it can be sampled. */
static void thumbnail_reserve_test(int dragging) {
  char error[128];
  GpuRenderer *renderer = gpu_renderer_create(NULL, error, sizeof error);
  App *a = calloc(1, sizeof *a);
  assert(renderer && a);
  a->w = a->h = 128;
  AppPose poses[] = {{100, {1, 0, 0, 1, 0, 0}, 1},
                     {110, {1, 0, 0, 1, 0, -8}, 1},
                     {120, {1, 0, 0, 1, 0, -96}, 1}};
  AppSlide slide = {
      .to = 5,
      .port = {0, 0, 128, 128},
      .count = dragging ? 1 : 3,
      .pose = poses,
      .follow = {
          .gesture = dragging ? 7 : 0, .down = 1, .density = 1, .most = 128, .way = 1}};
  AppAhead ahead = {.time = 100, .slides = 1, .slide = &slide};
  a->ahead = &ahead;
  GpuImage *images[5];
  for (int i = 0; i < 5; i++) {
    images[i] = plain(255, i * 50, 0);
    gpu_image_renewable(images[i]);
    a->image[a->nimage++] = (AppImage){.bytes = encoded,
                                       .resource = i,
                                       .x = i % 4 * 32,
                                       .y = i < 4 ? (dragging || i < 2 ? 32 : 0) : 160,
                                       .w = 24,
                                       .h = 24};
    a->paint[a->npaint++] =
        (AppPaint){.kind = PaintImage, .index = i, .clipped = 1, .clip = slide.port};
  }
  if (!dragging) {
    a->image[2].h = a->image[3].h = 4;
  }
  int before = textures, stored = immutable_textures;
  if (dragging) {
    /* Touch starts on a stationary grid. The first moving capture can
     * reuse the entire texture table, including the clipped fifth tile. */
    a->ahead = NULL;
    GpuScene *idle = gpu_scene_capture(
        a, &(GpuCapture){.user = images, .image = grid_image}, error, sizeof error);
    assert(idle && gpu_renderer_draw(renderer, idle, 0, 0) == 1);
    assert(textures == before + 4 && images[4]->pixels);
    gpu_scene_destroy(idle);
    a->bg = 0x0000ff;
    a->ahead = &ahead;
  }
  GpuScene *s = gpu_scene_capture(a, &(GpuCapture){.user = images, .image = grid_image},
                                  error, sizeof error);
  assert(s && gpu_renderer_draw(renderer, s, 0, 0) == 1 && textures == before + 4);
  GpuHold hold = {.finger = {{.gesture = 7, .y = -8, .time = 110}}};
  assert(gpu_scene_move(s, 110, &hold));
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
  assert(textures == before + 5 && images[4]->pixels);
  if (dragging) {
    /* At rest the virtual list drops its clipped row. The next drag can
     * immediately expose that row, before another reserve pass runs. */
    a->ahead = NULL;
    a->npaint = 4;
    a->bg = 0x404040;
    GpuScene *rest = gpu_scene_capture(
        a, &(GpuCapture){.user = images, .image = grid_image}, error, sizeof error);
    assert(rest && gpu_renderer_draw(renderer, rest, 0, 0) == 1);
    gpu_scene_destroy(rest);
    gpu_renderer_sweep(renderer);
    assert(images[4]->pixels);
  }
  hold.finger[0].y = -96;
  hold.finger[0].time = 120;
  assert(gpu_scene_move(s, 120, &hold));
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
  assert(textures == before + 5 && !images[4]->pixels);
  assert(immutable_textures == stored + 5);
  pixel(12, 76, 255, 200, 0);
  gpu_scene_destroy(s);
  gpu_renderer_destroy(renderer);
  for (int i = 0; i < 5; i++) {
    gpu_image_release(images[i]);
  }
  free(a);
}

/* Trim a full pool mid-glide and refill it before a whole grid appears.
 * Reserve exactly the storage that fits, without uploading any hidden row. */
static void thumbnail_budget_test(int width, int height) {
  enum { Total = 24, Visible = 4 };

  const int capacity = (1024 * 1024) / (4 * width * height);
  char error[128];
  GpuRenderer *renderer = gpu_renderer_create(NULL, error, sizeof error);
  App *a = calloc(1, sizeof *a);
  assert(renderer && a);
  a->w = a->h = 128;
  AppPose poses[] = {{100, {1, 0, 0, 1, 0, 0}, 1},
                     {300, {1, 0, 0, 1, 0, -20}, 1},
                     {310, {1, 0, 0, 1, 0, -160}, 1}};
  AppSlide slide = {.to = Total,
                    .port = {0, 0, 128, 128},
                    .count = 3,
                    .pose = poses,
                    .follow = {.down = 1}};
  AppAhead ahead = {.time = 100, .slides = 1, .slide = &slide};
  a->ahead = &ahead;
  GpuImage *images[Total];
  for (int i = 0; i < Total; i++) {
    unsigned char *pixels = malloc(width * height * 4);
    assert(pixels);
    for (int j = 0; j < width * height; j++) {
      memcpy(pixels + 4 * j, (unsigned char[]){255, 10 * i, 0, 255}, 4);
    }
    images[i] = gpu_image_take(pixels, width, height, 0);
    assert(images[i]);
    gpu_image_renewable(images[i]);
    a->image[a->nimage++] =
        (AppImage){.bytes = encoded,
                   .resource = i,
                   .x = i % 4 * 32,
                   .y = i < Visible ? 32 : 160 + (i - Visible) / 4 * 24,
                   .w = 24,
                   .h = 20};
    a->paint[a->npaint++] =
        (AppPaint){.kind = PaintImage, .index = i, .clipped = 1, .clip = slide.port};
  }
  int before = textures;
  GpuScene *s = gpu_scene_capture(a, &(GpuCapture){.user = images, .image = grid_image},
                                  error, sizeof error);
  assert(s && gpu_renderer_draw(renderer, s, 0, 0) == 1);
  assert(textures == before + Visible);
  for (int step = 1; step <= 20; step++) {
    if (step == 11) {
      int released = deleted;
      gpu_renderer_trim(renderer);
      assert(deleted == released + capacity);
      before += capacity;
    }
    assert(gpu_scene_move(s, 100 + 10 * step, NULL));
    assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
    int slots = 2 * ((step - 1) % 10 + 1);
    int prepared = slots < capacity ? slots : capacity;
    assert(textures == before + Visible + prepared);
  }
  for (int i = Visible; i < Total; i++) {
    assert(images[i]->pixels);
  }
  assert(gpu_scene_move(s, 310, NULL));
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
  assert(textures == before + Total);
  for (int i = Visible; i < Total; i++) {
    assert(!images[i]->pixels);
    pixel(12 + i % 4 * 32, 10 + (i - Visible) / 4 * 24, 255, 10 * i, 0);
  }
  gpu_scene_destroy(s);
  gpu_renderer_destroy(renderer);
  for (int i = 0; i < Total; i++) {
    gpu_image_release(images[i]);
  }
  free(a);
}

/* Eleven viewports of already resident images. The outer rows have no
 * intersection with the target, even before applying the scrolling clip. */
static void sliding_grid_test(void) {
  enum { Columns = 4, Visible = 16, Total = 11 * Visible };

  char error[128];
  GpuRenderer *renderer = gpu_renderer_create(NULL, error, sizeof error);
  App *a = calloc(1, sizeof *a);
  assert(renderer && a);
  a->w = a->h = 128;
  AppPose poses[] = {{.time = 100, .transform = {1, 0, 0, 1, 0, 0}, .opacity = 1},
                     {.time = 900, .transform = {1, 0, 0, 1, 0, -1280}, .opacity = 1}};
  AppSlide slide = {.to = Total,
                    .port = {0, 0, 128, 128},
                    .count = 2,
                    .pose = poses,
                    .follow = {.down = 1}};
  AppAhead ahead = {.time = 100, .slides = 1, .slide = &slide};
  a->ahead = &ahead;
  a->bg = 0x0000ff;
  a->bar[a->nbar++] = (AppScrollbar){.after = Total,
                                     .x = 94,
                                     .y = 16,
                                     .w = 4,
                                     .h = 12,
                                     .clip = slide.port,
                                     .color = 0xff0000,
                                     .fade_from = 900,
                                     .fade_to = 1100};
  for (int i = 0; i < 3; i++) {
    strip[i] = plain(255, 80 * i, 0);
  }
  for (int i = 0; i < Total; i++) {
    a->image[a->nimage++] = (AppImage){.bytes = encoded,
                                       .resource = i % 3,
                                       .x = 2 + 32 * (i % Columns),
                                       .y = 2 + 32 * (i / Columns),
                                       .w = 28,
                                       .h = 28};
    a->paint[a->npaint++] =
        (AppPaint){.kind = PaintImage, .index = i, .clipped = 1, .clip = slide.port};
  }
  GpuScene *s =
      gpu_scene_capture(a, &(GpuCapture){.image = strip_image}, error, sizeof error);
  assert(s && s->vertex_count == 6 * (Total + 1));
  int allocations = uploads;
  GLint streams[3] = {0};
  for (int row = 0; row <= 40; row += 5) {
    if (row) {
      assert(gpu_scene_move(s, 100 + 20 * row, NULL));
    }
    int start = draws;
    assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
    assert(draws - start == Visible + 1 &&
           vertex_bytes == (Visible + 1) * 6 * sizeof(GpuVertex));
    GLint current;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &current);
    int frame = row / 5;
    if (frame < 3) {
      assert(current && current != streams[0] && current != streams[1]);
      streams[frame] = current;
    }
    assert(current == streams[frame % 3] && vertex_offset == 0);
    assert(uploads == allocations + (frame < 3 ? frame + 1 : 3));
    pixel(16, 16, 255, 80 * ((row * Columns) % 3), 0);
    pixel(112, 80, 255, 80 * (((row + 2) * Columns + 3) % 3), 0);
  }
  /* The thumb is last in both buffers, but at different vertex offsets. */
  pixel(96, 20, 255, 0, 0);
  int before = uploads;
  assert(gpu_scene_move(s, 1000, NULL) && s->fade_base);
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
  pixel(96, 20, 128, 0, 128);
  assert(uploads == before);
  assert(gpu_scene_move(s, 1100, NULL));
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
  pixel(96, 20, 0, 0, 255);
  assert(vertex_bytes == Visible * 6 * sizeof(GpuVertex));
  gpu_scene_destroy(s);

  /* A release can cross several screens before the next layout arrives.
   * Check both edges of a centered capture, and both ends of the grid. */
  const int from[] = {20, 20, 1, 39}, to[] = {36, 4, 32, 8};
  slide.count = 1;
  for (int i = 0; i < 4; i++) {
    int offset = from[i] * 32;
    slide.follow = (AppFollow){.gesture = 7,
                               .down = 1,
                               .density = 2,
                               .offset = offset,
                               .most = 1280,
                               .way = 1,
                               .friction = GLIDE_FRICTION};
    for (int j = 0; j < Total; j++) {
      a->image[j].y = 2 + 32 * (j / Columns) - offset;
    }
    s = gpu_scene_capture(a, &(GpuCapture){.image = strip_image}, error, sizeof error);
    GpuHold hold = {.finger = {{.gesture = 7,
                                .time = 100,
                                .released = 1,
                                .speed_y = to[i] > from[i] ? 8000 : -8000}}};
    assert(s && gpu_scene_move(s, 600, &hold));
    assert(s->motions[0].now.transform[5] == offset - to[i] * 32);
    assert(gpu_scene_next_change(s, &hold, 600) == 900);
    int start = draws;
    assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
    assert(draws - start == Visible + 1 &&
           vertex_bytes == (Visible + 1) * 6 * sizeof(GpuVertex));
    pixel(16, 16, 255, 80 * ((to[i] * Columns) % 3), 0);
    pixel(112, 112, 255, 80 * (((to[i] + 3) * Columns + 3) % 3), 0);
    gpu_scene_destroy(s);
  }
  free(a);
  gpu_renderer_destroy(renderer);
  for (int i = 0; i < 3; i++) {
    gpu_image_release(strip[i]);
    strip[i] = NULL;
  }
}

/* The pixels of images that can be made again go once the GPU has them, and the texture
 * lives as long as anyone holds the image. */
static void renewable_test(void) {
  char error[128];
  GpuRenderer *renderer = gpu_renderer_create(NULL, error, sizeof error);
  assert(renderer);
  strip[0] = plain(255, 0, 0);
  strip[1] = plain(0, 255, 0);
  strip[2] = plain(0, 0, 255);
  gpu_image_renewable(strip[0]);
  gpu_image_renewable(strip[1]);
  int before = textures, removed = deleted;
  GpuScene *twice = strip_scene((int[]){0, 1, 0, 2}, 4);
  assert(twice->texture_count == 3 && gpu_scene_usable(twice));
  assert(strip[0]->pixels && strip[1]->pixels);
  uniform_writes = 0;
  assert(gpu_renderer_draw(renderer, twice, 0, 0) == 1);
  /* Two gamma writes and one shared pair of UV bounds and mapping. */
  assert(uniform_writes == 4);
  glUseProgram(0);
  assert(gpu_renderer_draw(renderer, twice, 0, 1) == 1);
  assert(uniform_writes == 4);
  twice->capture.text_gamma[0] += 0.25f;
  assert(gpu_renderer_draw(renderer, twice, 0, 1) == 1);
  assert(uniform_writes == 6);
  assert(textures == before + 3);
  assert(!strip[0]->pixels && !strip[1]->pixels && strip[2]->pixels);
  assert(gpu_image_usable(strip[0]) && gpu_scene_usable(twice));
  pixel(20, 20, 255, 0, 0);
  pixel(50, 20, 0, 255, 0);
  pixel(80, 20, 255, 0, 0);
  pixel(110, 20, 0, 0, 255);
  /* Out of the scene, but the host still holds both. */
  GpuScene *other = strip_scene((int[]){2}, 1);
  assert(gpu_renderer_draw(renderer, other, 0, 0) == 1);
  gpu_scene_destroy(twice);
  gpu_renderer_sweep(renderer);
  gpu_renderer_trim(renderer);
  assert(deleted == removed);
  GpuScene *back = strip_scene((int[]){1, 0}, 2);
  assert(gpu_renderer_draw(renderer, back, 0, 0) == 1);
  assert(textures == before + 3);
  pixel(20, 20, 0, 255, 0);
  pixel(50, 20, 255, 0, 0);
  /* A scene still holds the second when the host lets go of it. */
  GpuImage *red = strip[0];
  gpu_image_release(red);
  strip[0] = NULL;
  gpu_scene_destroy(other);
  other = strip_scene((int[]){2, 1}, 2);
  assert(gpu_renderer_draw(renderer, other, 0, 0) == 1);
  gpu_renderer_sweep(renderer);
  assert(deleted == removed);
  gpu_scene_destroy(back);
  gpu_renderer_sweep(renderer);
  assert(deleted == removed + 1);
  /* The context goes: an image whose pixels are in memory is still good. */
  strip[0] = plain(255, 255, 0);
  gpu_image_renewable(strip[0]);
  gpu_renderer_destroy(renderer);
  assert(!gpu_image_usable(strip[1]) && !gpu_scene_usable(other));
  assert(gpu_image_usable(strip[0]) && gpu_image_usable(strip[2]));
  renderer = gpu_renderer_create(NULL, error, sizeof error);
  assert(renderer && gpu_renderer_draw(renderer, other, 0, 0) == -1);
  assert(strstr(gpu_renderer_error(renderer), "went with the context"));
  gpu_scene_destroy(other);
  gpu_image_release(strip[1]);
  strip[1] = plain(0, 255, 0);
  gpu_image_renewable(strip[1]);
  other = strip_scene((int[]){0, 1, 2}, 3);
  gpu_renderer_forget(renderer);
  assert(gpu_scene_usable(other) && gpu_renderer_draw(renderer, other, 0, 0) == 1);
  pixel(20, 20, 255, 255, 0);
  pixel(50, 20, 0, 255, 0);
  pixel(80, 20, 0, 0, 255);
  gpu_scene_destroy(other);
  gpu_renderer_destroy(renderer);
  for (int i = 0; i < 3; i++) {
    gpu_image_release(strip[i]);
    strip[i] = NULL;
  }
}

static float distance_in(float x, float y, const AppClip *clip, const float *turn) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = 200;
  a->h = 100;
  if (turn) {
    AppPaint *open = &a->paint[a->npaint++];
    *open = (AppPaint){.kind = PaintTransformBegin, .index = 1};
    memcpy(open->transform, turn, sizeof open->transform);
  }
  a->image[0] =
      (AppImage){.bytes = encoded, .x = (int)x, .y = (int)y, .w = 20, .h = 10};
  AppPaint *p = &a->paint[a->npaint++];
  *p = (AppPaint){.kind = PaintImage};
  if (clip) {
    p->clipped = 1;
    p->clip = *clip;
  }
  if (turn) {
    a->paint[a->npaint++] = (AppPaint){.kind = PaintTransformEnd};
  }
  a->nimage = 1;
  char error[128];
  GpuScene *s =
      gpu_scene_capture(a, &(GpuCapture){.image = strip_image}, error, sizeof error);
  free(a);
  assert(s);
  gpu_scene_destroy(s);
  return distances[0];
}

static void distance_test(void) {
  AppClip list = {50, 20, 100, 60}, nothing = {60, 200, 40, 0};
  static const float half[6] = {.5f, 0, 0, .5f, 0, 0};
  assert(distance_in(0, 0, NULL, NULL) == 0);
  assert(distance_in(190, 95, NULL, NULL) == 0);
  assert(distance_in(300, 0, NULL, NULL) == .5f);
  assert(distance_in(-120, 0, NULL, NULL) == .5f);
  assert(distance_in(0, 350, NULL, NULL) == 2.5f);
  /* Inside the window, but outside the list it lies in. */
  assert(distance_in(60, 30, &list, NULL) == 0);
  assert(fabsf(distance_in(60, 90, &list, NULL) - .1f) < 1e-5f);
  assert(distance_in(60, 30, &nothing, NULL) > 0);
  /* At half the size it lies half as far away. */
  assert(distance_in(300, 0, NULL, half) == 0);
  assert(distance_in(600, 0, NULL, half) == .5f);
}

static int buffer_age(void *u) {
  (void)u;
  return age;
}

static GpuScene *squares(unsigned long first, unsigned long second) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  rect(a, 10, 10, 20, 20, 0, first);
  if (second) {
    rect(a, 60, 10, 20, 20, 0, second);
  }
  rect(a, 10, 60, 20, 20, 0, 0x0000ff);
  char error[128];
  GpuScene *s = gpu_scene_capture(a, &(GpuCapture){0}, error, sizeof error);
  free(a);
  assert(s && s->batch_count == 1 && s->batches[0].simple);
  return s;
}

static GpuScene *stacked(int swap) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  rect(a, swap ? 40 : 30, 40, 30, 30, 0, swap ? 0x00ff00 : 0xff0000);
  rect(a, swap ? 30 : 40, 40, 30, 30, 0, swap ? 0xff0000 : 0x00ff00);
  char error[128];
  GpuScene *s = gpu_scene_capture(a, &(GpuCapture){0}, error, sizeof error);
  free(a);
  assert(s);
  return s;
}

/* Boxes on all four sides of a changing one, each a draw call of its own. */
static GpuScene *neighbors(unsigned long color) {
  static const int at[5][4] = {{40, 40, 30, 30},
                               {0, 70, 128, 20},
                               {0, 20, 128, 20},
                               {20, 0, 20, 128},
                               {70, 0, 20, 128}};
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  a->bg = 0xffffff;
  for (int i = 0; i < 5; i++) {
    const int *p = at[i];
    rect(a, p[0], p[1], p[2], p[3], 0,
         i ? 0x204060 * (unsigned long)i & 0xffffff : color);
    a->paint[i].clipped = 1;
    a->paint[i].clip = (AppClip){p[0], p[1], p[2], p[3]};
  }
  char error[128];
  GpuScene *s = gpu_scene_capture(a, &(GpuCapture){0}, error, sizeof error);
  free(a);
  assert(s && s->batch_count == 5);
  return s;
}

static int region[4], regions, region_work;

static int region_count, region_pixels;

static void damage_region(void *u, const int rect[4], const int *rects, int count) {
  region_count = count;
  region_pixels = 0;
  for (int i = 0; i < count; i++) {
    region_pixels += rects[4 * i + 2] * rects[4 * i + 3];
  }
  (void)u;
  memcpy(region, rect, sizeof region);
  regions++;
  region_work = draws + uploads + textures;
}

static void full_region(int before) {
  static const int whole[4] = {0, 0, 128, 128};
  assert(!memcmp(region, whole, sizeof whole) && region_work == before);
}

static void frame(unsigned char *out) {
  glReadPixels(0, 0, 128, 128, GL_RGBA, GL_UNSIGNED_BYTE, out);
}

/* A refill replaces rows above and below the visible list. Their combined
 * geometry covers the screen, though neither can reach a visible pixel. */
static GpuScene *refill(unsigned long color, int top) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  a->bg = 0x202020;
  rect(a, 12, top, 104, 16, 0, color);
  rect(a, 12, 54, 104, 16, 0, 0x00ff00);
  rect(a, 12, 105, 104, 16, 0, color);
  for (int i = 0; i < a->npaint; i++) {
    a->paint[i].clipped = 1;
    a->paint[i].clip = (AppClip){10, 32, 108, 64};
  }
  char error[128];
  GpuScene *s = gpu_scene_capture(a, &(GpuCapture){0}, error, sizeof error);
  free(a);
  assert(s);
  return s;
}

static GpuScene *distant_edits(unsigned long first, unsigned long center,
                               unsigned long last) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  rect(a, 0, 0, 128, 128, 0, 0x234567);
  rect(a, 4, 5, 12, 12, 0, first);
  rect(a, 50, 50, 20, 20, 0, center);
  rect(a, 109, 109, 14, 14, 0, last);
  char error[128];
  GpuScene *s = gpu_scene_capture(a, &(GpuCapture){0}, error, sizeof error);
  free(a);
  assert(s);
  return s;
}

static void damage_test(void) {
  char error[256];
  GpuRenderer *r = gpu_renderer_create(
      &(GpuRenderHost){.buffer_age = buffer_age, .damage_region = damage_region}, error,
      sizeof error);
  assert(r);
  int rect[4];
  static unsigned char partial[128 * 128 * 4], full[128 * 128 * 4];
  age = 1;
  GpuScene *a = squares(0xff0000, 0x00ff00);
  int work = draws + uploads + textures;
  assert(gpu_renderer_draw(r, a, 0, 0) == 1 && !gpu_renderer_damage(r, rect));
  assert(regions == 1);
  full_region(work);
  GpuScene *b = squares(0xff0000, 0xffff00);
  work = draws + uploads + textures;
  int before_sorts = sorts;
  assert(gpu_renderer_draw(r, b, 0, 0) == 1 && gpu_renderer_damage(r, rect));
  assert(sorts == before_sorts); /* One changed quad between identical neighbors. */
  assert(rect[0] >= 57 && rect[0] <= 60 && rect[2] >= 20 && rect[2] <= 26);
  assert(rect[1] >= 128 - 33 && rect[3] >= 20 && rect[3] <= 26);
  assert(!memcmp(scissor, rect, sizeof rect));
  assert(regions == 2 && !memcmp(region, rect, sizeof rect) && region_work == work);
  pixel(70, 20, 255, 255, 0);
  pixel(20, 20, 255, 0, 0);
  pixel(20, 70, 0, 0, 255);
  frame(partial);
  work = draws + uploads + textures;
  assert(gpu_renderer_draw(r, b, 0, 1) == 1 && !gpu_renderer_damage(r, rect));
  assert(regions == 3);
  full_region(work);
  frame(full);
  assert(!memcmp(partial, full, sizeof full));
  gpu_scene_destroy(a);
  age = 2;
  GpuScene *c = squares(0xffffff, 0xffff00);
  assert(gpu_renderer_draw(r, c, 0, 0) == 1 && gpu_renderer_damage(r, rect));
  assert(rect[0] <= 10 && rect[2] <= 26 && scissor[0] <= 10 && scissor[2] >= 20);
  pixel(20, 20, 255, 255, 255);
  gpu_scene_destroy(b);
  age = 1;
  int before = draws, counted = regions;
  GpuScene *same = squares(0xffffff, 0xffff00);
  assert(gpu_renderer_draw(r, same, 0, 0) == 0 && draws == before &&
         regions == counted);
  /* Age two still has an old back buffer. An identical capture should
   * leave it alone and keep the last real change in the repair history. */
  age = 2;
  assert(gpu_renderer_draw(r, c, 0, 0) == 0 && draws == before && regions == counted);
  GpuScene *later = squares(0xffffff, 0xff00ff);
  assert(gpu_renderer_draw(r, later, 0, 0) == 1 && gpu_renderer_damage(r, rect));
  assert(rect[0] >= 57 && scissor[0] <= 10 && scissor[0] + scissor[2] >= 80);
  frame(partial);
  assert(gpu_renderer_draw(r, later, 0, 1) == 1);
  frame(full);
  assert(!memcmp(partial, full, sizeof full));
  gpu_scene_destroy(later);
  gpu_scene_destroy(c);
  age = 0;
  GpuScene *d = squares(0xffffff, 0x00ffff);
  before_sorts = sorts;
  assert(gpu_renderer_draw(r, d, 0, 0) == 1 && !gpu_renderer_damage(r, rect));
  assert(sorts == before_sorts); /* No buffer contents to repair. */
  pixel(70, 20, 0, 255, 255);
  age = 1;
  GpuScene *below = stacked(0), *above = stacked(1);
  assert(gpu_renderer_draw(r, below, 0, 0) == 1);
  pixel(50, 50, 0, 255, 0);
  before_sorts = sorts;
  assert(gpu_renderer_draw(r, above, 0, 0) == 1 && gpu_renderer_damage(r, rect));
  assert(sorts == before_sorts); /* New capture with changed stacking order. */
  assert(rect[2] <= 34 && rect[3] <= 34);
  pixel(50, 50, 255, 0, 0);
  /* Distinct keys sharing a bucket must still match in paint order. */
  below->quads[0].key = above->quads[1].key = 2;
  below->quads[1].key = above->quads[0].key = 4;
  assert(gpu_renderer_draw(r, below, 0, 1) == 1);
  assert(gpu_renderer_draw(r, above, 0, 0) == 1 && gpu_renderer_damage(r, rect));
  assert(rect[2] <= 34 && rect[3] <= 34);
  pixel(50, 50, 255, 0, 0);
  /* Boxes that only border on the change stay whole. */
  GpuScene *red = neighbors(0xff0000), *green = neighbors(0x00ff00);
  assert(gpu_renderer_draw(r, red, 0, 0) == 1);
  assert(gpu_renderer_draw(r, green, 0, 0) == 1 && gpu_renderer_damage(r, rect));
  frame(partial);
  assert(gpu_renderer_draw(r, green, 0, 1) == 1);
  frame(full);
  assert(!memcmp(partial, full, sizeof full));
  gpu_scene_destroy(red);
  gpu_scene_destroy(green);
  /* Separate distant edits even when they reach the back buffer through
   * different swaps. The middle must match a full redraw in both cases. */
  GpuScene *start = distant_edits(0xff0000, 0xabcdef, 0xff0000);
  GpuScene *middle = distant_edits(0x00ff00, 0xabcdef, 0xff0000);
  GpuScene *end = distant_edits(0x00ff00, 0xabcdef, 0x0000ff);
  for (int older = 0; older <= 1; older++) {
    age = 1;
    assert(gpu_renderer_draw(r, start, 0, 1) == 1);
    if (older) {
      assert(gpu_renderer_draw(r, middle, 0, 0) == 1 && region_count == 1);
      age = 2;
    }
    assert(gpu_renderer_draw(r, end, 0, 0) == 1 && gpu_renderer_damage(r, rect));
    assert(region_count == 2 && region_pixels < 800 && region[2] > 110 &&
           region[3] > 110);
    assert(older ? rect[2] < 20 : rect[2] > 110);
    frame(partial);
    assert(gpu_renderer_draw(r, end, 0, 1) == 1 && region_count == 1);
    frame(full);
    assert(!memcmp(partial, full, sizeof full));
  }
  /* Model the age-three buffer returned on Android. Erase the two previous
   * edits so that an incomplete repair fails the pixel comparison. */
  GpuScene *third = distant_edits(0x00ff00, 0xffffff, 0x0000ff);
  age = 1;
  assert(gpu_renderer_draw(r, start, 0, 1) == 1);
  assert(gpu_renderer_draw(r, middle, 0, 0) == 1);
  assert(gpu_renderer_draw(r, end, 0, 0) == 1);
  glEnable(GL_SCISSOR_TEST);
  glClearColor(1, 0, 0, 1);
  glScissor(4, 128 - 5 - 12, 12, 12);
  glClear(GL_COLOR_BUFFER_BIT);
  glScissor(109, 128 - 109 - 14, 14, 14);
  glClear(GL_COLOR_BUFFER_BIT);
  glDisable(GL_SCISSOR_TEST);
  age = 3;
  assert(gpu_renderer_draw(r, third, 0, 0) == 1 && region_count == 3);
  assert(region_pixels < 1500 && gpu_renderer_damage(r, rect) && rect[2] < 26);
  frame(partial);
  assert(gpu_renderer_draw(r, third, 0, 1) == 1);
  frame(full);
  assert(!memcmp(partial, full, sizeof full));
  gpu_scene_destroy(third);
  gpu_scene_destroy(start);
  gpu_scene_destroy(middle);
  gpu_scene_destroy(end);
  age = 1;
  /* Removing and adding the middle square shifts the blue suffix. */
  GpuScene *gap = squares(0xffffff, 0);
  assert(gpu_renderer_draw(r, d, 0, 1) == 1);
  for (int i = 0; i < 2; i++) {
    GpuScene *next = i ? d : gap;
    before_sorts = sorts;
    assert(gpu_renderer_draw(r, next, 0, 0) == 1 && gpu_renderer_damage(r, rect));
    assert(sorts == before_sorts && rect[0] >= 57 && rect[2] <= 26);
    frame(partial);
    assert(gpu_renderer_draw(r, next, 0, 1) == 1);
    frame(full);
    assert(!memcmp(partial, full, sizeof full));
  }
  GpuScene *old_rows = refill(0xff0000, 6), *new_rows = refill(0x0000ff, 6);
  GpuScene *entering = refill(0x0000ff, 25);
  assert(gpu_renderer_draw(r, old_rows, 0, 1) == 1);
  frame(partial);
  int prior_regions = regions;
  assert(gpu_renderer_draw(r, new_rows, 0, 0) == 0 && regions == prior_regions);
  assert(gpu_renderer_draw(r, new_rows, 0, 1) == 1);
  frame(full);
  assert(!memcmp(partial, full, sizeof full));
  for (int i = 0; i < 2; i++) {
    GpuScene *next = i ? new_rows : entering;
    assert(gpu_renderer_draw(r, next, 0, 0) == 1 && gpu_renderer_damage(r, rect));
    assert(rect[3] <= 14);
    frame(partial);
    assert(gpu_renderer_draw(r, next, 0, 1) == 1);
    frame(full);
    assert(!memcmp(partial, full, sizeof full));
  }
  gpu_scene_destroy(old_rows);
  gpu_scene_destroy(new_rows);
  gpu_scene_destroy(entering);
  gpu_scene_destroy(gap);
  gpu_renderer_forget(r);
  gpu_scene_destroy(same);
  gpu_scene_destroy(d);
  gpu_scene_destroy(below);
  gpu_scene_destroy(above);
  gpu_renderer_destroy(r);
}

static GpuImage *glyphs[3];

static int glyph_text(void *u, GpuBuilder *b, const AppText *t) {
  (void)u;
  int shift = t->font == 1;
  for (int i = t->font >= 3 ? 1 : 0; i < 3; i++) {
    float u = t->font == 4 && i == 1 ? .5f : 0;
    if (!gpu_builder_glyph_image(b, glyphs[(i + shift) % 3], t->x + i * 10, t->y, 8, 8,
                                 0x00ff00, u, 0, 1, 1)) {
      return 0;
    }
  }
  return 1;
}

static GpuScene *glyph_scene(int font) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  a->ntext = 1;
  a->text[0] = (AppText){.text = "cached", .x = 10, .y = 10, .font = font};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintText};
  GpuCapture capture = {.text = glyph_text};
  char error[128];
  GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
  free(a);
  assert(s && s->texture_count == 1 && s->textures[0].image && !s->textures[0].hash &&
         !s->textures[0].pixels);
  return s;
}

static void glyph_image_test(GpuRenderer *renderer) {
  for (int i = 0; i < 3; i++) {
    unsigned char mask[64];
    memset(mask, 255 >> i, sizeof mask);
    glyphs[i] = gpu_image_create(&(GpuPixels){mask, 8, 8, 8, 1});
    assert(glyphs[i]);
  }
  gpu_renderer_viewport(renderer, 0, 0);
  GpuScene *first = glyph_scene(0);
  assert(gpu_renderer_draw(renderer, first, 0, 0) == 1);
  pixel(12, 12, 0, 255, 0);
  pixel(22, 12, 0, 127, 0);
  pixel(32, 12, 0, 63, 0);
  int before = textures;
  GpuScene *second = glyph_scene(0);
  assert(second->textures[0].image == first->textures[0].image);
  assert(gpu_renderer_draw(renderer, second, 0, 0) == 1 && textures == before);
  GpuScene *rotated = glyph_scene(1);
  assert(rotated->textures[0].image != first->textures[0].image);
  assert(gpu_renderer_draw(renderer, rotated, 0, 0) == 1 && textures == before + 1);
  pixel(12, 12, 0, 127, 0);
  gpu_renderer_forget(renderer);
  gpu_scene_destroy(first);
  gpu_scene_destroy(second);
  gpu_scene_destroy(rotated);
  /* Dropping a leading mask repacks the atlas without changing the other
   * two labels. A different crop of the same mask still changes the key. */
  GpuScene *all = glyph_scene(0), *shorter = glyph_scene(3), *crop = glyph_scene(4);
  assert(all->vertices[6].uv[0] != shorter->vertices[0].uv[0]);
  assert(all->quads[1].key == shorter->quads[0].key);
  assert(all->quads[2].key == shorter->quads[1].key);
  assert(shorter->quads[0].key != crop->quads[0].key);
  assert(shorter->quads[1].key == crop->quads[1].key);
  gpu_scene_destroy(all);
  gpu_scene_destroy(shorter);
  gpu_scene_destroy(crop);
  for (int i = 0; i < 3; i++) {
    assert(glyphs[i]->references == 1);
    gpu_image_release(glyphs[i]);
  }
}

/* Refill a sliding window with one distinct label and seven repeated masks per
 * row. Each occurrence still has its own geometry and tint. */
static int row_text(void *user, GpuBuilder *b, const AppText *t) {
  GpuImage **images = user;
  return gpu_builder_glyph_image(b, images[t->font], t->x, t->y, 40, 20, t->color, 0, 0,
                                 1, 1);
}

static void refill_test(void) {
  enum { Total = 200, Rows = 32, Cells = 8, Steps = Total - Rows };

  GpuImage *images[Total + Cells - 1];
  unsigned char mask[40 * 20];
  for (int i = 0; i < Total + Cells - 1; i++) {
    memset(mask, i + 1, sizeof mask);
    images[i] = gpu_image_create(&(GpuPixels){mask, 40, 20, 40, GPU_MASK});
    assert(images[i]);
  }
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = 320;
  a->h = 240;
  a->npaint = a->ntext = Rows * Cells;
  AppPose poses[] = {{.transform = {1, 0, 0, 1, 0, 0}, .opacity = 1},
                     {.time = 400, .transform = {1, 0, 0, 1, 0, -400}, .opacity = 1}};
  AppSlide slide = {
      .to = a->npaint, .port = {0, 0, 320, 240}, .count = 2, .pose = poses};
  AppAhead ahead = {.slides = 1, .slide = &slide};
  a->ahead = &ahead;
  GpuCapture capture = {.text = row_text, .user = images};
  clock_t elapsed = 0;
  int height = 0;
  for (int step = 0; step <= Steps * 2; step++) {
    int first = Steps - abs(Steps - step);
    int reverse = step > Steps;
    poses[1].transform[5] = reverse ? 400 : -400;
    for (int i = 0; i < a->npaint; i++) {
      int col = i % Cells, row = i / Cells;
      a->paint[i] = (AppPaint){.kind = PaintText, .index = i};
      a->text[i] = (AppText){.text = "row",
                             .x = col * 40,
                             .y = row * 20 - reverse * 400,
                             .font = col ? Total + col - 1 : first + row,
                             .size = 16,
                             .color = row};
    }
    char error[128];
    clock_t start = clock();
    GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
    elapsed += clock() - start;
    assert(s && s->texture_count == 1 && s->vertex_count == Rows * Cells * 6);
    height = s->textures[0].height;
    /* 24 padded masks across, 39 distinct masks on two shelves. */
    assert(height == 44);
    const GpuImage *page = s->textures[0].image;
    for (int i = 0; i < a->npaint; i++) {
      const GpuVertex *v = &s->vertices[i * 6];
      int x = lroundf(v->uv[0] * page->width), y = lroundf(v->uv[1] * height);
      assert(x > 0 && x < page->width && y > 0 && y < height);
      assert(page->pixels[y * page->width + x] == a->text[i].font + 1);
    }
    gpu_scene_destroy(s);
  }
  printf("Sliding list: %d captures, %d atlas rows, %.2f ms CPU\n", Steps * 2 + 1,
         height, 1000.0 * elapsed / CLOCKS_PER_SEC);
  free(a);
  for (int i = 0; i < Total + Cells - 1; i++) {
    assert(images[i]->references == 1);
    gpu_image_release(images[i]);
  }
}

static int labels;

static int label(void *u, GpuBuilder *b, const AppButton *button) {
  (void)u;
  labels++;
  return !button->appearance.kind ||
         gpu_builder_rect(b, button->x, button->y, button->w, button->h, 0, 0, 0x00ff00,
                          0);
}

static void button_test(GpuRenderer *renderer) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  a->nbutton = 2;
  a->button[0] = (AppButton){.x = 10,
                             .y = 10,
                             .w = 30,
                             .h = 20,
                             .color = 0xff0000,
                             .border = 2,
                             .border_color = 0x0000ff};
  a->button[1] = (AppButton){.x = 60,
                             .y = 10,
                             .w = 30,
                             .h = 20,
                             .color = 0xff0000,
                             .appearance = {AppNativeButton, 0}};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintButton, .index = 0};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintButton, .index = 1};
  GpuCapture capture = {.button = label};
  char error[128];
  GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
  assert(s && labels == 2);
  gpu_renderer_viewport(renderer, 0, 0);
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
  pixel(25, 20, 255, 0, 0);
  pixel(10, 20, 0, 0, 255);
  pixel(75, 20, 0, 255, 0);
  gpu_renderer_forget(renderer);
  gpu_scene_destroy(s);
  free(a);
}

static void css_test(GpuRenderer *renderer) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  rect(a, 10, 10, 40, 40, 0, 0x0000ff);
  CssBorderPaint *paint = &a->rect[0].css_box;
  paint->active = 1;
  for (int i = 0; i < 4; i++) {
    paint->width[i] = 4;
    paint->color[i] = 0xffff0000;
    paint->style[i] = CSS_BORDER_SOLID;
    paint->shape[i] = 1;
  }
  /* A dashed top keeps the box one picture, not nine parts of a small one. */
  paint->style[0] = CSS_BORDER_DASHED;
  CssGradient gradient = {.direction_y = 1, .count = 2};
  gradient.stops[0].color = 0xffff0000;
  gradient.stops[1].color = 0xff0000ff;
  rect(a, 60, 10, 20, 40, 6, 0x00ff00);
  a->rect[1].background_gradient = &gradient;
  GpuCapture capture = {0};
  char error[128];
  GpuScene *first = gpu_scene_capture(a, &capture, error, sizeof error);
  GpuScene *second = gpu_scene_capture(a, &capture, error, sizeof error);
  assert(first && second && first->texture_count == 2);
  assert(first->textures[0].image &&
         first->textures[0].image == second->textures[0].image);
  assert(first->textures[1].image == second->textures[1].image);
  gpu_renderer_viewport(renderer, 0, 0);
  assert(gpu_renderer_draw(renderer, first, 0, 0) == 1);
  int before = textures;
  assert(gpu_renderer_draw(renderer, second, 0, 0) == 1 && textures == before);
  pixel(12, 30, 255, 0, 0);
  pixel(30, 30, 0, 0, 255);
  pixel(70, 12, 239, 0, 16);
  pixel(70, 48, 10, 0, 245);
  pixel(60, 10, 0, 0, 0);
  capture.scale = 2;
  GpuScene *dense = gpu_scene_capture(a, &capture, error, sizeof error);
  assert(dense && dense->textures[0].image->width == 80 &&
         dense->textures[1].image->height == 80 &&
         dense->textures[1].image->width == 1);
  a->rect[1].css_box.active = 1;
  CssBackgroundPaint *wash = &a->rect[1].css_box.background;
  wash->size[0] = wash->area[0] = 20;
  wash->size[1] = wash->area[1] = 40;
  capture.scale = 2.75f;
  GpuScene *column = gpu_scene_capture(a, &capture, error, sizeof error);
  assert(column && column->textures[1].image->width == 1 &&
         column->textures[1].image->height == 110);
  gpu_scene_destroy(column);
  wash->repeat[0] = 1;
  column = gpu_scene_capture(a, &capture, error, sizeof error);
  assert(column && column->textures[1].image->width == 55);
  gpu_scene_destroy(column);
  capture.scale = -1;
  assert(!gpu_scene_capture(a, &capture, error, sizeof error));
  assert(!strcmp(error, "invalid capture scale"));
  gpu_renderer_forget(renderer);
  gpu_scene_destroy(first);
  gpu_scene_destroy(second);
  gpu_scene_destroy(dense);
  free(a);
}

static void round_box(App *a) {
  memset(a, 0, sizeof *a);
  a->w = a->h = 128;
  rect(a, 14, 14, 100, 100, 0, 0x0000ff);
  CssBorderPaint *paint = &a->rect[0].css_box;
  paint->active = 1;
  for (int i = 0; i < 4; i++) {
    paint->shape[i] = 1;
    paint->radius[i * 2] = paint->radius[i * 2 + 1] = 50;
  }
}

static int bitmaps(App *a) {
  char error[128];
  GpuScene *s = gpu_scene_capture(a, NULL, error, sizeof error);
  assert(s);
  int count = s->texture_count;
  gpu_scene_destroy(s);
  return count;
}

/* Check the whole box against the signed distance, including the transition
 * from the solid interior to the antialiased corners of small thumbnail tiles. */
static void round_coverage_test(GpuRenderer *renderer) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  char error[128];
  unsigned char pixels[128][128][4];
  for (int radius = 2; radius <= 32; radius *= 4) {
    a->nrect = a->npaint = 0;
    rect(a, 16, 32, 96, 64, radius, 0xffffff);
    GpuScene *s = gpu_scene_capture(a, NULL, error, sizeof error);
    assert(s && s->batch_count == 1 && s->batches[0].translated_fill);
    /* Exercise the specialized program and the general clip shader against
     * the same independent reference. */
    for (int fast = 1; fast >= 0; fast--) {
      s->batches[0].translated_fill = fast;
      assert(gpu_renderer_draw(renderer, s, 0, 1) == 1);
      glReadPixels(0, 0, 128, 128, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
      for (int y = 0; y < 128; y++) {
        for (int x = 0; x < 128; x++) {
          float u = fabsf(x + .5f - 64) - 48 + radius;
          float v = fabsf(y + .5f - 64) - 32 + radius;
          float d = hypotf(fmaxf(u, 0), fmaxf(v, 0)) + fminf(fmaxf(u, v), 0) - radius;
          int expected = lroundf(255 * fminf(1, fmaxf(0, .5f - d)));
          assert(abs(pixels[y][x][0] - expected) <= 2);
        }
      }
    }
    gpu_scene_destroy(s);
  }
  free(a);
}

/* A rounded viewport can give a translation different horizontal and vertical
 * pixel widths. Compare the specialized program against the full clip shader
 * for both a one-pixel discrepancy and strongly stretched corners. */
static void unequal_scale_test(GpuRenderer *renderer) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  rect(a, 5, 7, 118, 70, 25, 0xffa040);
  rect(a, 21, 85, 72, 38, 0, 0x70a0ff);
  char error[128];
  GpuScene *s = gpu_scene_capture(a, NULL, error, sizeof error);
  assert(s && s->batch_count == 1 && s->batches[0].translated_fill);
  const int sizes[][2] = {{128, 128}, {128, 127}, {61, 119}, {121, 58}};
  unsigned char pixels[2][128 * 128 * 4];
  GLint fill = 0;
  for (int i = 0; i < 4; i++) {
    int w = sizes[i][0], h = sizes[i][1];
    gpu_renderer_viewport(renderer, w, h);
    for (int fast = 1; fast >= 0; fast--) {
      s->batches[0].translated_fill = fast;
      assert(gpu_renderer_draw(renderer, s, 0, 1) == 1);
      GLint program;
      glGetIntegerv(GL_CURRENT_PROGRAM, &program);
      if (!i && fast) {
        fill = program;
      }
      assert(fill && (program == fill) == fast);
      glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels[fast]);
    }
    for (int k = 0; k < w * h * 4; k++) {
      assert(abs(pixels[0][k] - pixels[1][k]) <= 2);
    }
  }
  gpu_renderer_viewport(renderer, 0, 0);
  gpu_scene_destroy(s);
  free(a);
}

/* An evenly rounded single-colour box is drawn by the rectangle shader; anything
 * the shader cannot draw keeps its painted bitmap. */
static void round_fill_test(GpuRenderer *renderer) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  char error[128];
  round_box(a);
  GpuScene *s = gpu_scene_capture(a, NULL, error, sizeof error);
  assert(s && s->texture_count == 0);
  gpu_renderer_viewport(renderer, 0, 0);
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
  pixel(64, 64, 0, 0, 255);
  pixel(20, 20, 0, 0, 0);
  gpu_scene_destroy(s);

  round_box(a);
  a->rect[0].css_box.radius[2] = 4;
  assert(bitmaps(a) == 1);
  round_box(a); /* an ellipse */
  for (int i = 0; i < 4; i++) {
    a->rect[0].css_box.radius[i * 2 + 1] = 20;
  }
  assert(bitmaps(a) == 1);
  round_box(a);
  for (int i = 0; i < 4; i++) {
    a->rect[0].css_box.width[i] = 3;
    a->rect[0].css_box.style[i] = CSS_BORDER_SOLID;
    a->rect[0].css_box.color[i] = 0xffff0000;
  }
  assert(bitmaps(a) == 1);
  /* Three matching edges still leave a visible stripe on the fourth. */
  CssBorderPaint *paint = &a->rect[0].css_box;
  for (int i = 0; i < 3; i++) {
    paint->color[i] = 0xff0000ff;
  }
  assert(bitmaps(a) == 1);
  paint->color[3] = 0xff0000ff;
  s = gpu_scene_capture(a, NULL, error, sizeof error);
  assert(s && s->texture_count == 0);
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
  pixel(64, 15, 0, 0, 255);
  pixel(64, 64, 0, 0, 255);
  pixel(20, 20, 0, 0, 0);
  gpu_scene_destroy(s);
  paint->style[1] = CSS_BORDER_GROOVE;
  assert(bitmaps(a) == 1);
  paint->style[1] = CSS_BORDER_SOLID;
  paint->background.clip[0] = 1;
  assert(bitmaps(a) == 1);
  paint->background.clip[0] = 0;
  a->rect[0].color = style_background_color(0x0000ff, 128);
  for (int i = 0; i < 4; i++) {
    paint->color[i] = style_argb(a->rect[0].color);
  }
  assert(bitmaps(a) == 1);
  round_box(a);
  a->rect[0].shadows.count = 1;
  a->rect[0].shadows.layers[0] = (BoxShadow){.y = 4, .blur = 8, .color = 0x80000000};
  assert(bitmaps(a) >= 1);
  round_box(a);
  CssGradient gradient = {.direction_y = 1, .count = 2};
  gradient.stops[0].color = 0xffff0000;
  gradient.stops[1].color = 0xff0000ff;
  a->rect[0].background_gradient = &gradient;
  assert(bitmaps(a) == 1);
  gpu_renderer_forget(renderer);
  free(a);

  const RadialGauge flat = {
      .radius = 100, .face = 0xff00796bu, .ink = 0xff00796bu, .value = -1};
  assert(radial_gauge_is_disc(&flat));
  RadialGauge marked = flat;
  marked.progress = 0.25f;
  assert(!radial_gauge_is_disc(&marked));
  marked = flat, marked.ticks = 4;
  assert(!radial_gauge_is_disc(&marked));
  marked = flat, marked.value = 0;
  assert(!radial_gauge_is_disc(&marked));
  marked = flat, marked.ink = 0xffffffffu;
  assert(!radial_gauge_is_disc(&marked));
}

static int gauge_image(void *user, GpuBuilder *b, const AppImage *image) {
  return gpu_builder_gauge(b, user, image->x, image->y, image->w, image->h);
}

static void gauge_draw(GpuRenderer *renderer, App *a, RadialGauge *gauge) {
  GpuCapture capture = {.user = gauge, .image = gauge_image};
  char error[128];
  GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
  assert(s && s->texture_count == 0);
  gpu_renderer_viewport(renderer, 0, 0);
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
  gpu_renderer_forget(renderer);
  gpu_scene_destroy(s);
}

/* The circle, its band, the sweep and the marks need no bitmap. */
static void gauge_test(GpuRenderer *renderer) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  a->bg = 0x0000ff;
  a->nimage = a->npaint = 1;
  a->image[0] = (AppImage){.x = -86, .y = -86, .w = 300, .h = 300};
  a->paint[0] = (AppPaint){.kind = PaintImage};
  RadialGauge gauge = {.radius = 60,
                       .progress = .25f,
                       .ticks = 4,
                       .face = 0xff000000u,
                       .ink = 0xffffffffu,
                       .value = -1};
  gauge_draw(renderer, a, &gauge);
  pixel(2, 2, 0, 0, 255);
  pixel(64, 64, 0, 0, 0);
  pixel(99, 28, 94, 94, 94);    /* swept */
  pixel(28, 99, 30, 30, 30);    /* not swept */
  pixel(64, 14, 242, 242, 242); /* passed mark */
  pixel(64, 114, 115, 115, 115);
  gauge.ticks = 0;
  gauge.progress = .001f;
  gauge_draw(renderer, a, &gauge);
  pixel(63, 114, 30, 30, 30);
  pixel(64, 114, 30, 30, 30);
  gauge.progress = .999f;
  gauge_draw(renderer, a, &gauge);
  pixel(63, 114, 94, 94, 94);
  pixel(64, 114, 94, 94, 94);
  gauge.progress = 1;
  gauge_draw(renderer, a, &gauge);
  pixel(63, 14, 94, 94, 94);
  pixel(64, 14, 94, 94, 94);
  free(a);
}

static void large_css_test(GpuRenderer *renderer) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  rect(a, 16, -18070, 358, 18762, 0, 0x0000ff);
  CssBorderPaint *paint = &a->rect[0].css_box;
  paint->active = 1;
  for (int i = 0; i < 4; i++) {
    paint->width[i] = 4;
    paint->color[i] = 0xffff0000;
    paint->style[i] = CSS_BORDER_SOLID;
    paint->shape[i] = 1;
    paint->radius[i * 2] = paint->radius[i * 2 + 1] = 12;
  }
  /* A dashed top keeps the box a picture, drawn in tiles. */
  paint->style[0] = CSS_BORDER_DASHED;

  const struct {
    int w, h, x, y;
    float scale;
  } cases[] = {{96, 18762, 10, -18400, 1},
               {96, 18762, 10, -18700, 1.25f},
               {18762, 96, -18700, 10, 2},
               {5000, 5000, -4900, -4900, 1},
               // Small enough for one picture, but larger than the view.
               {900, 3000, -800, -2900, 1}};

  char error[128];
  GpuScene *original = gpu_scene_capture(a, NULL, error, sizeof error);
  assert(original && original->texture_count <= 2);
  gpu_scene_destroy(original);
  gpu_renderer_viewport(renderer, 0, 0);
  for (unsigned n = 0; n < sizeof cases / sizeof cases[0]; n++) {
    a->rect[0].w = cases[n].w;
    a->rect[0].h = cases[n].h;
    a->rect[0].x = cases[n].x;
    a->rect[0].y = cases[n].y;
    GpuCapture capture = {.scale = cases[n].scale};
    GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
    GpuScene *again = gpu_scene_capture(a, &capture, error, sizeof error);
    assert(s && again && s->texture_count > 0 && s->texture_count <= 4);
    assert(s->texture_count == again->texture_count);
    for (size_t i = 0; i < s->texture_count; i++) {
      assert(s->textures[i].image == again->textures[i].image);
      assert(s->textures[i].width <= 514 && s->textures[i].height <= 514);
    }
    assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
    if (n == 0) {
      pixel(12, 30, 255, 0, 0);
      pixel(50, 31, 0, 0, 255);
      pixel(50, 32, 0, 0, 255); // Cross a source tile boundary.
    } else if (n == 1) {
      pixel(50, 50, 0, 0, 255);
      pixel(50, 60, 255, 0, 0);
      pixel(10, 61, 0, 0, 0); // Rounded bottom corner, not a tile corner.
      pixel(50, 64, 0, 0, 0);
    } else if (n == 2) {
      pixel(50, 50, 0, 0, 255);
      pixel(60, 50, 255, 0, 0);
      pixel(64, 50, 0, 0, 0);
    } else {
      pixel(50, 50, 0, 0, 255);
      pixel(98, 50, 255, 0, 0);
      pixel(50, 98, 255, 0, 0);
      pixel(101, 50, 0, 0, 0);
    }
    gpu_renderer_forget(renderer);
    gpu_scene_destroy(s);
    gpu_scene_destroy(again);
  }
  // Gradient samples must retain their full-box positions when scrolled.
  CssGradient gradient = {.direction_y = 1, .count = 2};
  gradient.stops[0].color = 0xffff0000;
  gradient.stops[1].color = 0xff0000ff;
  a->rect[0].x = 210;
  a->rect[0].y = -10200;
  a->rect[0].w = 96;
  a->rect[0].h = 20000;
  a->rect[0].background_gradient = &gradient;
  paint->background.size[0] = paint->background.area[0] = 96;
  paint->background.size[1] = paint->background.area[1] = 20000;
  a->paint[1] = a->paint[0];
  a->paint[0] = (AppPaint){
      .kind = PaintTransformBegin, .index = 1, .transform = {1, 0, 0, 1, -200, 0}};
  a->paint[2] = (AppPaint){.kind = PaintTransformEnd};
  a->npaint = 3;
  GpuScene *s = gpu_scene_capture(a, NULL, error, sizeof error);
  assert(s && s->texture_count == 2);
  assert(s->textures[0].image != s->textures[1].image);
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
  pixel(50, 39, 124, 0, 131);
  pixel(50, 40, 124, 0, 131);
  pixel(12, 30, 255, 0, 0);
  gpu_renderer_forget(renderer);
  gpu_scene_destroy(s);
  a->rect[0].x = 400;
  s = gpu_scene_capture(a, NULL, error, sizeof error);
  assert(s && s->texture_count == 0 && s->vertex_count == 0);
  gpu_scene_destroy(s);
  free(a);
}

/* The pixels of a view at this scale, from the bottom row up. */
static unsigned char *draw_scaled(GpuRenderer *renderer, App *a, float scale,
                                  int size) {
  GpuCapture capture = {.scale = scale};
  char error[128];
  GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
  assert(s);
  gpu_renderer_viewport(renderer, size, size);
  assert(gpu_renderer_draw(renderer, s, 0, 1) == 1);
  unsigned char *p = malloc((size_t)size * size * 4);
  assert(p);
  glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, p);
  gpu_renderer_forget(renderer);
  gpu_scene_destroy(s);
  return p;
}

/* At a fractional scale a 1px border is one whole row of display pixels, wherever
 * the box starts, and boxes that touch leave neither a gap nor an overlap. */
/* The top of quad I of scene S on draw_quad()'s 1/256 pixel grid at SCALE. */
static long quad_top(const GpuScene *s, size_t i, float scale) {
  return lroundf(s->quads[i].bounds[1] * scale * 256);
}

static long quad_height(const GpuScene *s, size_t i, float scale) {
  return lroundf((s->quads[i].bounds[3] - s->quads[i].bounds[1]) * scale * 256);
}

/* The box clipping quad I of scene S: its top and bottom in pixels at SCALE. */
static void quad_clip(const GpuScene *s, size_t i, float scale, long *top, long *bottom) {
  const GpuBatch *b = NULL;
  for (size_t k = 0; k < s->batch_count; k++) {
    if (s->batches[k].first <= (int)(6 * i) &&
        (int)(6 * i) < s->batches[k].first + s->batches[k].count) {
      b = &s->batches[k];
    }
  }
  assert(b && b->clip_count == 1);
  const GpuClip *c = &b->clips[0];
  *top = lroundf((c->box[1] - c->inverse[5]) * scale * 256);
  *bottom = lroundf((c->box[1] - c->inverse[5] + c->box[3]) * scale * 256);
}

/* At 125 % a scroll of a unit moves some rows by one pixel and others by two, and
 * changes the heights of boxes by a pixel, as each is snapped to the display on its
 * own. The contents of a scrolled box (App.scrolled) are snapped as if they stood at
 * their unscrolled places, moved by the whole pixels nearest the scroll: every row
 * moves by the same pixels and keeps its height, the box itself and its clip stand
 * still, and so does a stuck row. */
static void scrolled_grid_test(void) {
  const float scale = 1.25f;
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 64;
  enum { ROWS = 6 };
  long top[8][ROWS + 3], height[8][ROWS + 3], clip_top[8], clip_bottom[8];
  for (int scroll = 0; scroll < 8; scroll++) {
    a->nrect = a->npaint = 0;
    rect(a, 4, 4, 56, 56, 0, 0xffffff); /* the box, with a border of a unit */
    a->rect[0].border = 1;
    a->rect[0].border_color = 0;
    AppClip clip = {5, 5, 54, 54};
    for (int i = 0; i < ROWS; i++) {
      rect(a, 8, 7 + 7 * i - scroll, 40, 7, 0, 0x2040ff);
      a->paint[a->npaint - 1].clipped = 1;
      a->paint[a->npaint - 1].clip = clip;
    }
    /* A stuck header stands at the top of the box whatever the scroll. */
    rect(a, 8, 5, 40, 5, 0, 0xff4020);
    a->paint[a->npaint - 1].clipped = 1;
    a->paint[a->npaint - 1].clip = clip;
    a->paint[a->npaint - 1].stuck = 1;
    a->nscrolled = 1;
    a->scrolled[0] = (AppScrolled){1, a->npaint, 0, scroll, clip, {4, 4, 56, 56}};
    GpuCapture capture = {.scale = scale};
    char error[256];
    GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
    assert(s);
    /* The box's fill and border, the rows, then the stuck row. */
    assert(s->vertex_count == 6 * (size_t)(ROWS + 3));
    for (int i = 0; i < ROWS + 3; i++) {
      top[scroll][i] = quad_top(s, (size_t)i, scale);
      height[scroll][i] = quad_height(s, (size_t)i, scale);
    }
    quad_clip(s, 2, scale, &clip_top[scroll], &clip_bottom[scroll]);
    gpu_scene_destroy(s);
  }
  for (int scroll = 1; scroll < 8; scroll++) {
    long moved = -256 * lroundf(scroll * scale);
    for (int i = 0; i < 2; i++) {
      assert(top[scroll][i] == top[0][i] && height[scroll][i] == height[0][i]);
    }
    for (int i = 2; i < ROWS + 2; i++) {
      if (top[scroll][i] - top[0][i] != moved || height[scroll][i] != height[0][i]) {
        fprintf(stderr, "row %d at scroll %d: top %ld from %ld (%ld wanted), height %ld "
                        "from %ld\n",
                i - 2, scroll, top[scroll][i], top[0][i], top[0][i] + moved,
                height[scroll][i], height[0][i]);
        abort();
      }
    }
    assert(top[scroll][ROWS + 2] == top[0][ROWS + 2]);
    assert(clip_top[scroll] == clip_top[0] && clip_bottom[scroll] == clip_bottom[0]);
    assert(clip_top[0] == 256 * lroundf(5 * scale) && top[0][ROWS + 2] == clip_top[0]);
  }
  free(a);
}

/* A row half a pixel off the display grid keeps its height, and moves by the pixels of
 * the scroll, also as it passes over the window's top edge, where a half would round
 * the other way if it rounded away from zero. */
static void scrolled_edge_test(void) {
  const float scale = 1.25f;
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 64;
  long top[8], height[8];
  for (int scroll = 0; scroll < 8; scroll++) {
    a->nrect = a->npaint = 0;
    rect(a, 8, 2 - scroll, 40, 6, 0, 0x2040ff);
    a->nscrolled = 1;
    a->scrolled[0] =
        (AppScrolled){0, a->npaint, 0, scroll, {0, 0, 64, 64}, {0, 0, 64, 64}};
    GpuCapture capture = {.scale = scale};
    char error[256];
    GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
    assert(s && s->vertex_count == 6);
    top[scroll] = quad_top(s, 0, scale);
    height[scroll] = quad_height(s, 0, scale);
    gpu_scene_destroy(s);
  }
  for (int scroll = 1; scroll < 8; scroll++) {
    if (top[scroll] - top[0] != -256 * lroundf(scroll * scale) ||
        height[scroll] != height[0]) {
      fprintf(stderr, "row at scroll %d: top %ld from %ld, height %ld from %ld\n",
              scroll, top[scroll], top[0], height[scroll], height[0]);
      abort();
    }
  }
  free(a);
}

static void border_scale_test(GpuRenderer *renderer) {
  static const float scales[] = {1.25f, 1.5f, 1.75f, 2};
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 64;
  for (int css = 0; css < 2; css++) {
    for (int n = 0; n < 4; n++) {
      a->nrect = a->npaint = 0;
      for (int i = 0; i < 2; i++) {
        rect(a, 5, 3 + 21 * i, 41, 21, 0, 0x0000ff);
        AppRect *r = &a->rect[i];
        r->border = css ? 0 : 1;
        r->border_color = 0xff0000;
        r->css_box = (CssBorderPaint){.active = css};
        for (int e = 0; css && e < 4; e++) {
          r->css_box.width[e] = r->css_box.shape[e] = 1;
          r->css_box.color[e] = 0xffff0000;
          r->css_box.style[e] = CSS_BORDER_SOLID;
        }
      }
      float scale = scales[n];
      int size = (int)(64 * scale), line = scale < 2 ? 1 : 2;
      unsigned char *p = draw_scaled(renderer, a, scale, size);
      int top = (int)roundf(3 * scale), middle = (int)roundf(24 * scale),
          bottom = (int)roundf(45 * scale), x = (int)(20 * scale);
      for (int y = 0; y < size; y++) {
        const unsigned char *c = p + ((size_t)(size - 1 - y) * size + x) * 4;
        int inside = y >= top && y < bottom;
        int edge = inside && (y < top + line || y >= bottom - line ||
                              (y >= middle - line && y < middle + line));
        if (abs(c[0] - (edge ? 255 : 0)) > 3 || c[1] > 3 ||
            abs(c[2] - (inside && !edge ? 255 : 0)) > 3) {
          fprintf(stderr, "border at scale %g, css %d, row %d: %u %u %u\n", scale, css,
                  y, c[0], c[1], c[2]);
          abort();
        }
      }
      free(p);
    }
  }
  gpu_renderer_viewport(renderer, 0, 0);
  free(a);
}

/* A box taller than the view is drawn in tiles. Nothing shows between two of them, also
 * when the box starts between two pixels or is turned. */
static void box_tiles_test(GpuRenderer *renderer) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 64;
  CssGradient gradient = {.direction_y = 1, .count = 2};
  gradient.stops[0].color = gradient.stops[1].color = 0xffff0000;
  rect(a, -300, -280, 600, 600, 0, 0xff0000);
  a->rect[0].css_box.active = 1;
  a->rect[0].background_gradient = &gradient;
  a->rect[0].css_box.background.size[0] = a->rect[0].css_box.background.area[0] = 600;
  a->rect[0].css_box.background.size[1] = a->rect[0].css_box.background.area[1] = 600;
  a->paint[1] = a->paint[0];
  a->paint[2] = (AppPaint){.kind = PaintTransformEnd};
  a->npaint = 3;
  for (int turned = 0; turned < 2; turned++) {
    for (int n = 0; n < 8; n++) {
      float turn = turned ? .02f : 0;
      a->paint[0] = (AppPaint){.kind = PaintTransformBegin,
                               .index = 1,
                               .transform = {1, turn, -turn, 1, n * .13f, n * .13f}};

      enum { SIZE = 112 };

      unsigned char *p = draw_scaled(renderer, a, 1.75f, SIZE);
      for (int i = 0; i < SIZE * SIZE; i++) {
        if (p[i * 4] < 252 || p[i * 4 + 1] > 3) {
          fprintf(stderr, "box tiles %d, %d: %u %u at %d, %d\n", turned, n, p[i * 4],
                  p[i * 4 + 1], i % SIZE, SIZE - 1 - i / SIZE);
          abort();
        }
      }
      free(p);
    }
  }
  gpu_renderer_viewport(renderer, 0, 0);
  free(a);
}

/* Boxes of all sizes share the picture of their shadow. Its parts leave no cracks, also
 * when the box is turned, and the box covers what they leave out. */
static void shadow_parts_test(GpuRenderer *renderer) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 200;
  a->bg = 0xffffff;
  for (int i = 0; i < 2; i++) {
    rect(a, 50, i ? 120 : 40, i ? 60 : 90, i ? 40 : 70, 0, 0);
    a->rect[i].shadows = (BoxShadows){.count = 1, .layers = {{.y = 4, .blur = 6}}};
    a->rect[i].shadows.layers[0].color = 0xff000000 | (unsigned)i;
  }
  assert(bitmaps(a) == 1);
  for (int n = 0; n < 12; n++) {
    const float scale = n % 2 ? 1.25f : 1, angle = (float)(n / 2) * .13f;
    const int size = (int)(200 * scale), w = n % 4 < 2 ? 90 : 20;
    a->w = a->h = (int)ceilf((float)size / scale);
    a->nrect = 1;
    a->npaint = 3;
    a->rect[0].w = w;
    a->rect[0].shadows.layers[0] =
        (BoxShadow){.x = 5, .y = -3, .spread = 9, .color = 0xff000000};
    const double c = cos(angle), t = sin(angle);
    a->paint[0] = (AppPaint){
        .kind = PaintTransformBegin,
        .index = 1,
        .transform = {c, t, -t, c, 100 - 100 * c + 100 * t, 100 - 100 * t - 100 * c}};
    a->paint[1] = (AppPaint){.kind = PaintRect};
    a->paint[2] = (AppPaint){.kind = PaintTransformEnd};
    unsigned char *seen = draw_scaled(renderer, a, scale, size);
    for (int i = 0; i < size * size; i++) {
      double x = (i % size + .5) / scale - 100;
      double y = (size - 1 - i / size + .5) / scale - 100;
      double bx = c * x + t * y + 100, by = c * y - t * x + 100;
      if (bx > 48 && bx < 57 + w && by > 30 && by < 114) {
        assert(!seen[i * 4] && !seen[i * 4 + 1] && !seen[i * 4 + 2]);
      }
    }
    free(seen);
  }
  gpu_renderer_forget(renderer);
  free(a);
}

/* An outline keeps whole pixels around the box where that is drawn. The lines and
 * distances are those of Chromium. */
static void outline_scale_test(GpuRenderer *renderer) {
  static const struct {
    float scale;
    int width, offset, line, gap;
  } cases[] = {{1, 2, 3, 2, 3},       {1.25f, 2, 3, 2, 3},  {1.25f, 1, 0, 1, 0},
               {1.25f, 2, -3, 2, -3}, {1.25f, 2, 5, 2, 6},  {1.5f, 1, 1, 1, 1},
               {1.5f, 2, 3, 3, 4},    {1.5f, 2, -5, 3, -7}, {1.75f, 2, 3, 3, 5},
               {1.75f, 2, -1, 3, -1}, {2.25f, 2, 3, 4, 6},  {2.25f, 1, -4, 2, -9}};

  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 64;
  for (size_t n = 0; n < 2 * sizeof cases / sizeof *cases; n++) {
    int css = n & 1, width = cases[n / 2].width, offset = cases[n / 2].offset;
    int pad = width + offset, size = (int)(64 * cases[n / 2].scale);
    a->nrect = a->npaint = 0;
    rect(a, 17 - pad, 19 - pad, 31 + 2 * pad, 31 + 2 * pad, 0, STYLE_TRANSPARENT);
    AppRect *r = &a->rect[0];
    r->outline = (unsigned char)width;
    r->outline_offset = (short)offset;
    r->border = (unsigned char)(css ? 0 : width);
    r->border_color = 0xff0000;
    r->css_box = (CssBorderPaint){.active = css};
    for (int e = 0; css && e < 4; e++) {
      r->css_box.width[e] = (float)width;
      r->css_box.shape[e] = 1;
      r->css_box.color[e] = 0xffff0000;
      r->css_box.style[e] = CSS_BORDER_SOLID;
    }
    float scale = cases[n / 2].scale;
    unsigned char *p = draw_scaled(renderer, a, scale, size);
    int top = (int)roundf(19 * scale) - cases[n / 2].gap,
        bottom = (int)roundf(50 * scale) + cases[n / 2].gap, line = cases[n / 2].line;
    for (int y = 0; y < size; y++) {
      const unsigned char *c =
          p + ((size_t)(size - 1 - y) * size + (int)(32 * scale)) * 4;
      int edge = (y >= top - line && y < top) || (y >= bottom && y < bottom + line);
      if (abs(c[0] - (edge ? 255 : 0)) > 3 || c[1] > 3 || c[2] > 3) {
        fprintf(stderr, "outline %d/%d at scale %g, css %d, row %d: %u %u %u\n", width,
                offset, scale, css, y, c[0], c[1], c[2]);
        abort();
      }
    }
    free(p);
  }
  gpu_renderer_viewport(renderer, 0, 0);
  free(a);
}

/* A buffer freed and reallocated at the same address with new pixels is new
 * content: the scene must upload it, not reuse the old buffer's texture. */
static unsigned char *reuse_pixels;

static int reuse_image(void *u, GpuBuilder *b, const AppImage *im) {
  (void)u;
  GpuPixels p = {reuse_pixels, 1100, 2, 1100 * 4, 0};
  return gpu_builder_texture(b, &p, im->x, im->y, im->w, im->h, 0, 0xffffffff);
}

static GpuScene *reuse_scene(void) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 32;
  a->nimage = 1;
  a->image[0] = (AppImage){.x = 0, .y = 0, .w = 16, .h = 16};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintImage};
  GpuCapture capture = {.image = reuse_image};
  char error[128];
  GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
  free(a);
  assert(s);
  return s;
}

static void address_reuse_test(void) {
  size_t size = (size_t)1100 * 2 * 4;
  reuse_pixels = malloc(size);
  assert(reuse_pixels);
  memset(reuse_pixels, 0x11, size);
  GpuScene *first = reuse_scene();
  const void *address = reuse_pixels;
  free(reuse_pixels);
  reuse_pixels = malloc(size);
  assert(reuse_pixels);
  memset(reuse_pixels, 0xee, size);
  GpuScene *second = reuse_scene();
  printf("GPU address reuse: %s\n",
         (const void *)reuse_pixels == address ? "same address" : "new address");
  assert(first->texture_count == 1 && second->texture_count == 1);
  assert(first->textures[0].image && second->textures[0].image);
  assert(first->textures[0].image != second->textures[0].image);
  free(reuse_pixels);
  reuse_pixels = NULL;
  gpu_scene_destroy(first);
  gpu_scene_destroy(second);
}

static App *scene_app(void) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  rect(a, 4, 4, 40, 40, 10, 0xff0000);
  a->ntext = 1;
  a->text[0].text = "owned";
  a->paint[a->npaint++] = (AppPaint){.kind = PaintText};
  a->nimage = 2;
  a->image[0] = (AppImage){.x = 70, .y = 5, .w = 8, .h = 8};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintImage};
  a->image[1] = (AppImage){.x = 100, .y = 5, .w = 12, .h = 12, .scene3d = (void *)1};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintImage, .index = 1};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintOpacityBegin, .index = 32768};
  rect(a, 4, 60, 20, 20, 0, 0xff0000);
  rect(a, 14, 60, 20, 20, 0, 0xff0000);
  a->paint[a->npaint++] = (AppPaint){.kind = PaintOpacityEnd};
  rect(a, 90, 60, 30, 30, 0, 0xff0000);
  a->paint[a->npaint - 1].shape_count = 1;
  a->paint[a->npaint - 1].shape =
      (AppShape){.kind = APP_SHAPE_CIRCLE, .x = 90, .y = 60, .w = 20, .h = 20};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintTransformBegin};
  a->paint[a->npaint++] = (AppPaint){
      .kind = PaintTransformBegin, .index = 1, .transform = {1, 0, 0, 1, 30, 0}};
  rect(a, 2, 90, 10, 10, 0, 0xff0000);
  a->paint[a->npaint++] = (AppPaint){.kind = PaintTransformEnd};
  rect(a, 50, 90, 20, 20, 4, 0xffffff);
  a->rect[a->nrect - 1].shadows = (BoxShadows){
      .count = 1, .layers = {{.x = 3, .y = 3, .blur = 4, .color = 0x800000ff}}};
  return a;
}

/* Closing the inner group adds the seventeenth batch and clip. Both
 * arrays grow while the opening clips still determine the final pixels. */
static void group_clips_test(void) {
  char error[128];
  App *a = calloc(1, sizeof *a);
  GpuRenderer *renderer = gpu_renderer_create(NULL, error, sizeof error);
  assert(a && renderer);
  a->w = a->h = 128;
  a->bg = 0x0000ff;
  a->paint[a->npaint++] = (AppPaint){.kind = PaintOpacityBegin,
                                     .index = 65535,
                                     .clipped = 1,
                                     .clip = {16, 0, 112, 128}};
  a->paint[a->npaint++] = (AppPaint){
      .kind = PaintOpacityBegin, .index = 65535, .clipped = 1, .clip = {0, 0, 64, 128}};
  for (int i = 0; i < 14; i++) {
    rect(a, 0, 0, 128, 128, 0, 0xff0000);
    AppPaint *p = &a->paint[a->npaint - 1];
    p->clipped = 1;
    p->clip = (AppClip){0, i, 128, 100};
  }
  a->paint[a->npaint++] = (AppPaint){.kind = PaintOpacityEnd};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintOpacityEnd};
  GpuScene *s = gpu_scene_capture(a, NULL, error, sizeof error);
  free(a);
  assert(s && s->batch_count == 18 && s->clip_count == 18);
  for (size_t i = 0; i < s->batch_count; i++) {
    assert(s->batches[i].clip_count == 1 && s->batches[i].clips == s->clips + i);
  }
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
  pixel(8, 40, 0, 0, 255);
  pixel(32, 40, 255, 0, 0);
  pixel(80, 40, 0, 0, 255);
  gpu_scene_destroy(s);
  gpu_renderer_destroy(renderer);
}

static void failure_test(void) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 32;
  a->nimage = 1;
  a->image[0] = (AppImage){.x = 1, .y = 1, .w = 8, .h = 8, .scene3d = (void *)1};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintImage};
  a->ntext = 1;
  a->text[0].text = "owned";
  a->paint[a->npaint++] = (AppPaint){.kind = PaintText};
  GpuCapture capture = {
      .text = failing_text, .retain_three = retain, .release_three = release};
  char error[128];
  int before = released;
  assert(!gpu_scene_capture(a, &capture, error, sizeof error));
  assert(!strcmp(error, "capture provider failed"));
  assert(released == before + 1 && retained == released);
  a->npaint = 0;
  a->paint[a->npaint++] = (AppPaint){.kind = PaintOpacityEnd};
  assert(!gpu_scene_capture(a, &capture, error, sizeof error));
  assert(!strcmp(error, "unbalanced opacity end"));
  a->paint[0] = (AppPaint){.kind = PaintOpacityBegin, .index = 65535};
  assert(!gpu_scene_capture(a, &capture, error, sizeof error));
  assert(!strcmp(error, "unclosed scene group"));
  free(a);
}

/* Two moving views, one inside the other, over and under things at rest. SPIN turns,
 * grows and fades the outer one; the inner one slides behind a clip. */
static void place(double time, AppPose *outer, AppPose *inner) {
  float a = (float)time * .004f, k = .6f + (float)time * .003f;
  *outer = (AppPose){.time = time, .opacity = .9f - (float)time * .004f};
  float turn[6] = {k * cosf(a), k * sinf(a), -k * sinf(a), k * cosf(a), 60, 58};
  memcpy(outer->transform, turn, sizeof turn);
  *inner = (AppPose){.time = time, .opacity = 1};
  float slide[6] = {1, 0, 0, 1, -40 + (float)time * .5f, 0};
  memcpy(inner->transform, slide, sizeof slide);
}

enum { MOVE_STEPS = 100 };

static App *moving_app(double time, AppAhead *ahead, AppMotion *motions,
                       AppPose poses[2][MOVE_STEPS + 1]) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  a->bg = 0x102030;
  AppPose outer, inner;
  place(time, &outer, &inner);
  rect(a, 0, 40, 128, 12, 0, 0x808000);
  AppPaint *p = &a->paint[a->npaint++];
  *p = (AppPaint){.kind = PaintTransformBegin, .index = 5};
  memcpy(p->transform, outer.transform, sizeof p->transform);
  a->paint[a->npaint++] = (AppPaint){.kind = PaintOpacityBegin,
                                     .index = (int)(outer.opacity * 65535 + .5f)};
  rect(a, -30, -30, 60, 60, 12, 0xff0000);
  p = &a->paint[a->npaint++];
  *p = (AppPaint){.kind = PaintTransformBegin,
                  .index = 9,
                  .clipped = 1,
                  .clip = {-24, -24, 48, 48}};
  memcpy(p->transform, inner.transform, sizeof p->transform);
  rect(a, -20, -20, 40, 40, 20, 0x00ff00);
  a->paint[a->npaint - 1].clipped = 1;
  a->paint[a->npaint - 1].clip = (AppClip){-20, -20, 40, 30};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintTransformEnd, .index = 1};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintOpacityEnd};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintTransformEnd, .index = 1};
  rect(a, 60, 0, 6, 128, 0, 0x0000ff);
  for (int i = 0; i <= MOVE_STEPS; i++) {
    place(time + i, &poses[0][i], &poses[1][i]);
  }
  motions[0] = (AppMotion){
      .index = 9, .count = MOVE_STEPS + 1, .pose = poses[1], .owners = 1 << 3};
  motions[1] = (AppMotion){
      .index = 5, .count = MOVE_STEPS + 1, .pose = poses[0], .owners = 1 << 4};
  *ahead = (AppAhead){.time = time, .count = 2, .motion = motions};
  a->ahead = ahead;
  return a;
}

static GpuScene *moving_scene(double time) {
  static AppPose poses[2][MOVE_STEPS + 1];
  static AppMotion motions[2];
  static AppAhead ahead;
  char error[256] = "";
  App *a = moving_app(time, &ahead, motions, poses);
  GpuScene *s = gpu_scene_capture(a, NULL, error, sizeof error);
  free(a);
  /* The scene keeps its own copy. */
  memset(poses, 0, sizeof poses);
  memset(motions, 0, sizeof motions);
  memset(&ahead, 0, sizeof ahead);
  assert(s && !*error);
  return s;
}

static unsigned char *drawn(GpuRenderer *renderer, GpuScene *s) {
  unsigned char *pixels = malloc(128 * 128 * 4);
  assert(pixels && gpu_renderer_draw(renderer, s, 0, 1) == 1);
  glReadPixels(0, 0, 128, 128, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
  return pixels;
}

static int differences(const unsigned char *a, const unsigned char *b) {
  int count = 0;
  for (int i = 0; i < 128 * 128 * 4; i++) {
    count += abs(a[i] - b[i]) > 4;
  }
  return count;
}

/* Check damage bounds against the all six rendered vertices, including the
 * two shared corners of rotated rows and moving opacity groups. */
static void check_quad_bounds(const GpuScene *s) {
  for (size_t v = 0; v < s->vertex_count; v += 6) {
    const GpuVertex *x = s->vertices + v;
    assert(!memcmp(x + 1, x + 4, sizeof *x));
    assert(!memcmp(x + 2, x + 3, sizeof *x));
    const float *bounds = s->quads[v / 6].bounds;
    for (int axis = 0; axis < 2; axis++) {
      float low = INFINITY, high = -INFINITY;
      for (int i = 0; i < 6; i++) {
        float at = s->vertices[v + i].position[axis];
        low = fminf(low, at);
        high = fmaxf(high, at);
      }
      assert(bounds[axis] == low && bounds[axis + 2] == high);
    }
  }
}

/* A scene moved on to a time shows what a scene of that time shows. */
static void move_test(GpuRenderer *renderer) {
  gpu_renderer_viewport(renderer, 128, 128);
  gpu_renderer_forget(renderer);
  GpuScene *s = moving_scene(10);
  assert(gpu_scene_time(s) == 10 && gpu_scene_moves_until(s, NULL) == 110);
  unsigned char *start = drawn(renderer, s);
  assert(!gpu_scene_move(s, 10, NULL) && !gpu_scene_move(s, 5, NULL));
  double times[] = {11, 26.5, 27, 60, 93, 110, 400};
  for (size_t i = 0; i < sizeof times / sizeof *times; i++) {
    assert(gpu_scene_move(s, times[i], NULL) == (times[i] != 400));
    GpuScene *fresh = moving_scene(fmin(times[i], 110));
    check_quad_bounds(s);
    check_quad_bounds(fresh);
    unsigned char *moved = drawn(renderer, s), *want = drawn(renderer, fresh);
    int wrong = differences(moved, want), far = differences(start, want);
    if (wrong > 24 || (times[i] > 20 && far < 1000)) {
      fprintf(stderr, "moved to %g: %d values differ, %d from the start\n", times[i],
              wrong, far);
      abort();
    }
    free(moved);
    free(want);
    gpu_scene_destroy(fresh);
  }
  free(start);
  gpu_scene_destroy(s);
  /* Partial redraw after a move leaves nothing behind. */
  s = moving_scene(10);
  free(drawn(renderer, s));
  age = 1;
  assert(gpu_scene_move(s, 70, NULL) && gpu_renderer_draw(renderer, s, 0, 0) == 1);
  unsigned char *partial = malloc(128 * 128 * 4);
  glReadPixels(0, 0, 128, 128, GL_RGBA, GL_UNSIGNED_BYTE, partial);
  unsigned char *full = drawn(renderer, s);
  assert(!differences(partial, full));
  age = 0;
  free(partial);
  free(full);
  gpu_scene_destroy(s);
}

/* Two shifted boxes, somewhere between two pixels at TIME. */
static GpuScene *sliding_scene(double time, float scale) {
  AppPose poses[2][3];
  AppMotion motions[2];
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  for (int i = 0; i < 2; i++) {
    for (int j = 0; j < 3; j++) {
      double at = time + 40 * j;
      poses[i][j] = (AppPose){.time = at, .opacity = 1};
      float shift[6] = {1, 0, 0, 1, (float)(i ? 20 - at * .03 : at * .1), i ? 0 : .3f};
      memcpy(poses[i][j].transform, shift, sizeof shift);
    }
    motions[i] = (AppMotion){.index = i + 1, .count = 3, .pose = poses[i]};
    AppPaint *p = &a->paint[a->npaint++];
    *p = (AppPaint){.kind = PaintTransformBegin, .index = i + 1};
    memcpy(p->transform, poses[i][0].transform, sizeof p->transform);
    rect(a, 10, 10 + 40 * i, 20, 20, 6 * i, i ? 0x00ff00 : 0xff0000);
    a->paint[a->npaint++] = (AppPaint){.kind = PaintTransformEnd, .index = 1};
  }
  AppAhead ahead = {.time = time, .count = 2, .motion = motions};
  a->ahead = &ahead;
  char error[256] = "";
  GpuCapture capture = {.scale = scale};
  GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
  free(a);
  assert(s && !*error);
  return s;
}

/* Shifted views stand on the same whole pixels whether the window or the program moved
 * them there, from every place between two pixels, and don't drift. */
static void slide_test(GpuRenderer *renderer) {
  for (int start = 0; start < 10; start++) {
    double time = start * 1.3;
    GpuScene *s = sliding_scene(time, 1);
    for (int i = 0; i < 25; i++) {
      time += 3.1;
      gpu_scene_move(s, time, NULL);
      GpuScene *fresh = sliding_scene(time, 1);
      unsigned char *moved = drawn(renderer, s), *want = drawn(renderer, fresh);
      int wrong = differences(moved, want);
      if (wrong) {
        fprintf(stderr, "slid from %g to %g: %d values differ\n", start * 1.3, time,
                wrong);
        abort();
      }
      free(moved);
      free(want);
      gpu_scene_destroy(fresh);
    }
    gpu_scene_destroy(s);
  }
}

/* A list in a frame, scrolled to where it is at TIME. Every third row clips what it
 * holds, one holds a turned box, and a box around the list lies below it. */
static int list_place(double time) {
  return 5 + (int)lround(time * .7);
}

static int rounded;

static GpuScene *capture_list(double time, int start, float scale, int gliding,
                              const AppFollow *follow, const AppGlide *glide) {
  enum { ROWS = 24, HIGH = 23, STEPS = 40 };

  AppPose poses[STEPS + 1];
  AppSlideClip clips[ROWS];
  const AppClip port = {9, 14, 90, 80};
  const AppShape round = {
      .kind = APP_SHAPE_ROUND, .x = 9, .y = 14, .w = 90, .h = 80, .radius = 12};
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  a->bg = 0x102030;
  rect(a, 4, 9, 100, 90, 8, 0x808000);
  int from = a->npaint, count = 0;
  for (int i = 0; i < ROWS; i++) {
    int y = port.y + i * HIGH - start, first = a->npaint;
    if (i % 3 == 2) {
      rect(a, 12, y - 4, 40, HIGH + 6, 5, 0xff0000 + i * 9);
      AppClip inner = {14, y, 30, HIGH - 5};
      clips[count++] = (AppSlideClip){first, {14, i * HIGH, 30, HIGH - 5}};
      a->paint[first].clip = app_clip_intersect(inner, port);
    } else if (i % 3 == 1) {
      AppPaint *p = &a->paint[a->npaint++];
      *p = (AppPaint){.kind = PaintTransformBegin, .index = i + 1, .clip = port};
      float turn[6] = {.8f, .6f, -.6f, .8f, 60, (float)y + 10};
      memcpy(p->transform, turn, sizeof turn);
      rect(a, -8, -8, 16, 16, 3, 0x00ff00);
      a->paint[a->npaint++] = (AppPaint){.kind = PaintTransformEnd, .index = 1};
    } else {
      rect(a, 9, y, 90, HIGH - 3, 0, 0x4040ff - i * 7);
      a->paint[first].clip = port;
    }
    a->paint[first].clipped = 1;
    a->paint[first].shape = round;
    a->paint[first].shape_count = rounded;
  }
  int to = a->npaint;
  /* A short thumb, as on a long list. It travels the remaining 72 points. */
  float rate = (port.h - 8.f) / (ROWS * HIGH - port.h);
  a->bar[a->nbar++] = (AppScrollbar){.from = from,
                                     .after = to,
                                     .travel = {0, rate},
                                     .x = port.x + port.w - 4,
                                     .y = port.y + start * rate,
                                     .w = 4,
                                     .h = 8,
                                     .clip = port,
                                     .color = 0xff00ff};
  rect(a, 100, 0, 6, 128, 0, 0x00ffff);
  for (int i = 0; i <= STEPS; i++) {
    double at = time + 8 * i;
    poses[i] = (AppPose){.time = at, .transform = {1, 0, 0, 1, 0, 0}, .opacity = 1};
    poses[i].transform[5] = (float)(list_place(time) - list_place(at));
  }
  AppSlide slide = {.from = from,
                    .to = to,
                    .port = port,
                    .shape = rounded ? round : (AppShape){0},
                    .clip = clips,
                    .clip_count = count,
                    .clip_y = port.y - start,
                    .count = follow ? 1 : STEPS + 1,
                    .pose = poses,
                    .follow = follow ? *follow
                                     : (AppFollow){.down = 1,
                                                   .offset = start,
                                                   .most = ROWS * HIGH - port.h}};
  if (glide) {
    slide.glide = *glide;
    AppGlide sample = *glide;
    for (int i = 1; i <= STEPS; i++) {
      ui_glide_move(&sample.curve, poses[i].time);
      poses[i].transform[5] =
          (float)app_glide_shift(&sample, start, 0, slide.follow.most);
    }
  }
  AppAhead ahead = {.time = time, .slides = gliding, .slide = &slide};
  a->ahead = &ahead;
  char error[256] = "";
  GpuCapture capture = {.scale = scale};
  GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
  free(a);
  assert(s && !*error);
  return s;
}

static GpuScene *list_at(double time, int start, float scale, int gliding,
                         const AppFollow *follow) {
  return capture_list(time, start, scale, gliding, follow, NULL);
}

static GpuScene *list_scene(double time, float scale, int gliding) {
  return list_at(time, list_place(time), scale, gliding, NULL);
}

static void same_list(GpuRenderer *renderer, GpuScene *s, int start) {
  GpuScene *fresh = list_at(0, start, 1, 0, NULL);
  unsigned char *moved = drawn(renderer, s), *want = drawn(renderer, fresh);
  int wrong = differences(moved, want);
  if (wrong) {
    fprintf(stderr, "list held at %d: %d values differ\n", start, wrong);
    abort();
  }
  free(moved);
  free(want);
  gpu_scene_destroy(fresh);
}

/* The window lets a list go with the finger, and glide when the finger lets go. */
static void follow_test(GpuRenderer *renderer) {
  AppFollow follow = {.gesture = 7,
                      .down = 1,
                      .finger = 300,
                      .density = 2,
                      .offset = 100,
                      .most = 190,
                      .way = 1,
                      .friction = GLIDE_FRICTION};
  GpuScene *s = list_at(1000, 100, 1, 1, &follow);
  GpuHold hold = {.finger = {{.gesture = 6, .y = 0, .time = 1010}}};
  assert(!gpu_scene_moves_until(s, &hold) && !gpu_scene_move(s, 1016, &hold));
  GpuFinger *finger = hold.finger;
  *finger = (GpuFinger){.gesture = 7, .y = 261, .time = 1010};
  assert(gpu_scene_moves_until(s, &hold) == 1010);
  assert(gpu_scene_move(s, 1016, &hold));
  same_list(renderer, s, 119);
  /* A second sample arrives after the renderer advanced past its timestamp.
   * Without another runtime scene the new position still needs one frame. */
  GpuPace pace = {.interval = 16, .shown = 1016};
  assert(!gpu_pace_next(&pace, s, &hold));
  /* A replacement with no newer finger position waits for input. */
  pace.held = 1;
  assert(gpu_pace_next(&pace, s, &hold) == 1040);
  /* A fresh finger sample needs no grace period for a runtime picture.
   * A stopped gesture cannot take that shortcut. */
  finger->time = 1020;
  finger->y = 251;
  assert(gpu_pace_next(&pace, s, &hold) == 1032);
  pace.held = 0;
  assert(gpu_pace_next(&pace, s, &hold) == 1032);
  finger->stopped = 1021;
  assert(gpu_pace_next(&pace, s, &hold) == 1040);
  finger->stopped = 0;
  finger->time = 1015;
  finger->y = 341;
  double alarm = gpu_pace_next(&pace, s, &hold);
  /* Its event time is old but its pixels are new. Do not wait half a
   * frame for the runtime to send the same position. */
  assert(alarm == 1032 && gpu_pace_due(&pace, s, alarm, &hold));
  same_list(renderer, s, 80);
  assert(!gpu_scene_has_input(s, &hold, pace.shown));
  /* A late replacement may already contain a newer finger position. Its
   * own transform then agrees with input, but the display still shows 80.
   * Repeating the same position must keep the normal wait for input. */
  GpuPace replacement = pace;
  AppFollow moved = follow;
  moved.finger = 341;
  moved.offset = 80;
  GpuScene *same = list_at(1031, 80, 1, 1, &moved);
  assert(!gpu_pace_scene(&replacement, same, &hold));
  assert(gpu_pace_next(&replacement, same, &hold) == 1056);
  gpu_scene_destroy(same);
  moved.finger = finger->y = 321;
  moved.offset = 90;
  GpuScene *newer = list_at(1031, 90, 1, 1, &moved);
  assert(!gpu_pace_scene(&replacement, newer, &hold));
  assert(!gpu_scene_has_input(newer, &hold, replacement.shown));
  assert(gpu_pace_next(&replacement, newer, &hold) == 1048);
  assert(gpu_pace_due(&replacement, newer, 1048, &hold));
  same_list(renderer, newer, 90);
  assert(!gpu_pace_next(&replacement, newer, &hold));
  gpu_scene_destroy(newer);
  finger->y = 340.5f; /* Same rounded position. */
  assert(!gpu_scene_has_input(s, &hold, pace.shown));
  finger->time = pace.shown;
  finger->y = 345;
  assert(gpu_pace_next(&pace, s, &hold) == 1048);
  finger->stopped = pace.shown;
  assert(!gpu_scene_has_input(s, &hold, pace.shown));
  finger->stopped = 0;
  finger->y = 341;
  assert(!gpu_pace_next(&pace, s, &hold));
  /* The end of the list holds it. */
  finger->y = 60;
  finger->released = 1;
  finger->time = pace.shown;
  alarm = gpu_pace_next(&pace, s, &hold);
  assert(alarm == 1056 && gpu_pace_due(&pace, s, alarm, &hold));
  same_list(renderer, s, 190);
  finger->y = 40;
  assert(!gpu_pace_next(&pace, s, &hold));
  /* It stands where the program's own glide stands. */
  *finger = (GpuFinger){.gesture = 7, .released = 1, .y = 290, .time = 1020};
  finger->speed_y = 800;
  finger->slowest = 100;
  Glide g;
  ui_glide_start(&g, 1020, 2, GLIDE_FRICTION, 210, 800, INT_MIN, INT_MAX, 0);
  assert(gpu_scene_moves_until(s, &hold) > 1200);
  for (double time = 1030; time < 1200; time += 17) {
    ui_glide_move(&g, time);
    gpu_scene_move(s, time, &hold);
    same_list(renderer, s, (int)lround(g.place / 2.0));
  }
  /* The next finger stops it, until the program has a scene for that one. */
  hold.finger[1] = hold.finger[0];
  hold.finger[1].stopped = 1100;
  hold.finger[0] = (GpuFinger){.gesture = 8, .y = 10, .time = 1100};
  ui_glide_start(&g, 1020, 2, GLIDE_FRICTION, 210, 800, INT_MIN, INT_MAX, 0);
  ui_glide_move(&g, 1100);
  assert(gpu_scene_moves_until(s, &hold) == 1100);
  gpu_scene_move(s, 1300, &hold);
  same_list(renderer, s, (int)lround(g.place / 2.0));
  /* A third contact displaces the first from the input history. A redraw of
   * this scene must not return either the rows or the thumb to the start. */
  hold.finger[1] = hold.finger[0];
  hold.finger[0] = (GpuFinger){.gesture = 9, .y = 290, .time = 1320};
  assert(!gpu_scene_move(s, 1330, &hold));
  same_list(renderer, s, (int)lround(g.place / 2.0));
  /* A slow one stays, and so does a pager's page. */
  *finger = (GpuFinger){.gesture = 7, .released = 1, .y = 290, .time = 1400};
  finger->speed_y = finger->slowest = 100;
  gpu_scene_move(s, 1500, &hold);
  same_list(renderer, s, 105);
  gpu_scene_destroy(s);
}

/* Stop waking the renderer when the mounted rows run out. */
static void reach_test(GpuRenderer *renderer) {
  for (int i = 0; i < 4; i++) {
    int reverse = i & 1;
    int offset = reverse ? 452 : 20;
    int least = i == 3 ? 320 : 0, most = i == 2 ? 175 : 472;
    int target = reverse ? least : most;
    AppFollow f = {.gesture = 7,
                   .down = 1,
                   .finger = 120,
                   .density = 2,
                   .offset = offset,
                   .least = least,
                   .most = most,
                   .way = 1,
                   .friction = GLIDE_FRICTION};
    GpuScene *s = list_at(1000, offset, 1, 1, &f);
    GpuHold hold = {.finger = {{.gesture = 7,
                                .y = 120,
                                .time = 1000,
                                .released = 1,
                                .speed_y = reverse ? -8000 : 8000}}};
    assert(gpu_scene_next_change(s, &hold, 1000) == 1000);
    assert(gpu_scene_move(s, 1180, &hold));
    same_list(renderer, s, target);
    assert(gpu_scene_moves_until(s, &hold) > 1180);
    assert(isinf(gpu_scene_next_change(s, &hold, 1180)));
    assert(!gpu_scene_move(s, 1210, &hold));
    /* A later release at a different point still needs the first frame. */
    hold.finger[0].time = 1209;
    assert(gpu_scene_next_change(s, &hold, 1210) == 1210);
    assert(gpu_scene_move(s, 1210, &hold));
    gpu_scene_destroy(s);
    /* A recycled scene must not keep solving the old finger's glide. */
    s = list_at(1210, offset, 1, 0, NULL);
    assert(!s->follow.gesture && !gpu_scene_move(s, 1220, &hold));
    gpu_scene_destroy(s);
  }
}

/* The stop can lie between sampled poses. Compare the rows, nested clips and
 * scrollbar with a fresh draw through both normal and mirrored motion. */
static void caught_pixels_test(GpuRenderer *renderer) {
  for (int way = -1; way <= 1; way += 2) {
    AppGlide glide = {.density = 1.75, .last = 200, .way = way};
    ui_glide_start(&glide.curve, 100, 1.75f, GLIDE_FRICTION, 350, 1200, INT_MIN,
                   INT_MAX, 0);
    GpuScene *scene = capture_list(100, 200, 1, 1, NULL, &glide);
    for (int ms = 3; ms < 240; ms += 13) {
      GpuHold hold = {0};
      gpu_hold_add(&hold, APP_GLIDE_OWNER, 100 + ms);
      ui_glide_move(&glide.curve, 100 + ms);
      int place = 200 + way * ((int)lround(glide.curve.place / 1.75) - 200);
      gpu_scene_move(scene, 116 + ms, &hold);
      same_list(renderer, scene, place);
      assert(!gpu_scene_move(scene, 132 + ms, &hold));
    }
    gpu_scene_destroy(scene);
  }
}

/* Each new finger catches a fast fling and sends it back before it settles. */
static void reversal_test(GpuRenderer *renderer) {
  int offset = 200;
  for (int i = 0; i < 12; i++) {
    double time = 1000 + i * 50;
    int speed = i % 2 ? -8000 : 8000;
    AppFollow follow = {.gesture = i + 1,
                        .down = 1,
                        .finger = 120,
                        .density = 2,
                        .offset = offset,
                        .least = offset - 120,
                        .most = offset + 120,
                        .way = 1,
                        .friction = GLIDE_FRICTION};
    GpuScene *s = list_at(time, offset, 1, 1, &follow);
    GpuHold hold = {.finger = {{.gesture = i + 2, .time = time + 40},
                               {.gesture = i + 1,
                                .y = 120,
                                .time = time,
                                .released = 1,
                                .speed_y = speed,
                                .stopped = time + 40}}};
    Glide g;
    ui_glide_start(&g, time, 2, GLIDE_FRICTION, 2 * offset, speed, INT_MIN, INT_MAX, 0);
    /* Neither the list nor its thumb may outrun the mounted rows. */
    int displayed = offset;
    const GpuMotion *list = &s->motions[0];
    assert(list->axis == 5 && list->offset == offset && list->least == offset - 120 &&
           list->most == offset + 120 && s->motion_count == 2 && !s->motions[1].axis);
    for (int ms = 8; ms <= 48; ms += 8) {
      ui_glide_move(&g, time + (ms > 40 ? 40 : ms));
      gpu_scene_move(s, time + ms, &hold);
      int place = (int)lround(g.place / 2.0);
      displayed = place < offset - 120   ? offset - 120
                  : place > offset + 120 ? offset + 120
                                         : place;
      assert(list->offset - (int)lroundf(list->now.transform[list->axis]) == displayed);
      same_list(renderer, s, displayed);
    }
    assert(abs(displayed - offset) == 120);
    offset = displayed;
    gpu_scene_destroy(s);
  }
}

/* The window slides a list on to where the program would draw it: rows come into sight
 * at one end and go at the other, clips inside go along and the frame stays. */
static void list_test(GpuRenderer *renderer) {
  GpuScene *s = list_scene(0, 1, 1), *still = list_scene(0, 1, 0);
  unsigned char *moved = drawn(renderer, s), *want = drawn(renderer, still);
  assert(!differences(moved, want));
  assert(gpu_scene_batch_count(still) && gpu_scene_moves_until(s, NULL) == 320);
  for (int i = 1; i <= 41; i++) {
    double time = 8 * i;
    assert(gpu_scene_move(s, time, NULL) == (i <= 40));
    check_quad_bounds(s);
    GpuScene *fresh = list_scene(fmin(time, 320), 1, i % 2);
    free(moved);
    free(want);
    moved = drawn(renderer, s);
    want = drawn(renderer, fresh);
    int wrong = differences(moved, want);
    if (wrong) {
      fprintf(stderr, "list slid to %g: %d values differ\n", time, wrong);
      abort();
    }
    gpu_scene_destroy(fresh);
  }
  free(moved);
  free(want);
  gpu_scene_destroy(s);
  gpu_scene_destroy(still);
  /* A finger stops it. */
  s = list_scene(0, 1, 1);
  GpuHold finger = {0};
  gpu_hold_add(&finger, APP_GLIDE_OWNER, 80);
  assert(gpu_scene_moves_until(s, &finger) == 80);
  assert(gpu_scene_move(s, 200, &finger) && !gpu_scene_move(s, 80, NULL));
  gpu_scene_destroy(s);
}

/* A resting list needs no new app scene or GPU polling while its thumb waits.
 * The render thread fades it at the display cadence, even with no app frames. */
static void scrollbar_fade_test(GpuRenderer *renderer) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  a->bg = 0x0000ff;
  for (int i = 0; i < 60; i++) {
    rect(a, 4, i * 2, 64, 2, 0, 0x00ff00);
  }
  AppAhead ahead = {.time = 100};
  a->ahead = &ahead;
  a->bar[a->nbar++] = (AppScrollbar){.x = 80,
                                     .y = 24,
                                     .w = 4,
                                     .h = 12,
                                     .clip = {0, 0, 128, 128},
                                     .color = 0xff0000,
                                     .fade_from = 500,
                                     .fade_to = 750};
  char error[128];
  GpuScene *s = gpu_scene_capture(a, NULL, error, sizeof error);
  assert(s && gpu_scene_moves_until(s, NULL) == 750);
  GpuPace p = {.interval = 16};
  assert(gpu_pace_scene(&p, s, NULL));
  gpu_renderer_viewport(renderer, 0, 0);
  assert(gpu_renderer_draw(renderer, s, 0, 1) == 1);
  pixel(82, 30, 255, 0, 0);
  assert(!gpu_scene_move(s, 500, NULL));
  int frames = 0, initial_uploads = uploads;
  assert(s->fade_count == 1 && s->fades[0].count == 6 && s->vertex_count >= 61 * 6);
  for (double due; (due = gpu_pace_next(&p, s, NULL));) {
    assert(due > 500 && due < 790);
    assert(gpu_pace_due(&p, s, due, NULL));
    assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
    assert(++frames <= 16);
    if (frames == 8) {
      pixel(82, 30, 124, 0, 131);
    }
  }
  assert(frames == 16 && uploads == initial_uploads);
  pixel(15, 30, 0, 255, 0);
  pixel(82, 30, 0, 0, 255);
  /* Removing the fully transparent thumb on an idle refill changes no pixel. */
  GpuRenderer *idle = gpu_renderer_create(&(GpuRenderHost){.buffer_age = buffer_age},
                                          error, sizeof error);
  assert(idle);
  age = 1;
  assert(gpu_renderer_draw(idle, s, 0, 1) == 1);
  a->nbar = 0;
  GpuScene *rest = gpu_scene_capture(a, NULL, error, sizeof error);
  assert(rest && gpu_renderer_draw(idle, rest, 0, 0) == 0);
  assert(gpu_renderer_draw(idle, rest, 0, 1) == 1);
  pixel(82, 30, 0, 0, 255);
  gpu_scene_destroy(rest);
  gpu_renderer_destroy(idle);
  age = 0;
  a->nbar = 1;
  gpu_scene_destroy(s);
  /* A fresh capture halfway through the same fade must agree. */
  ahead.time = 625;
  s = gpu_scene_capture(a, NULL, error, sizeof error);
  assert(s && gpu_renderer_draw(renderer, s, 0, 0) == 1);
  pixel(82, 30, 128, 0, 128);
  /* The GPU still holds the earlier version when an update was skipped. */
  assert(gpu_scene_move(s, 650, NULL) && gpu_scene_move(s, 700, NULL));
  initial_uploads = uploads;
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1 && uploads == initial_uploads + 1);
  pixel(82, 30, 51, 0, 204);
  gpu_scene_destroy(s);
  free(a);
}

/* At 60 Hz, let the renderer alone advance the list for 300 ms. Compare
 * every damage key with a full recomputation, including stationary controls. */
static void list_cadence_test(void) {
  char error[256];
  GpuRenderer *renderer = gpu_renderer_create(
      &(GpuRenderHost){.buffer_age = buffer_age}, error, sizeof error);
  assert(renderer);
  age = 1;
  int rect[4];
  static unsigned char partial[128 * 128 * 4], full[128 * 128 * 4];
  GpuScene *s = list_scene(100, 1, 1);
  GpuScene *whole = list_scene(100, 1, 1);
  /* Track a row that starts below the screen and enters during the glide. */
  size_t row = 0;
  while (row < s->vertex_count / 6 && s->quads[row].bounds[1] < s->height) {
    row++;
  }
  assert(row < s->vertex_count / 6 && !s->quads[row].key);
  int entered = 0;
  GpuPace p = {.interval = 1000.0 / 60};
  assert(gpu_pace_scene(&p, s, NULL));
  assert(gpu_renderer_draw(renderer, s, 0, 1) == 1);
  for (int i = 1; i <= 18; i++) {
    double tick = 100 + i * p.interval;
    assert(fabs(gpu_pace_next(&p, s, NULL) - tick) < .001);
    /* An early swap and a run of blocked swaps must both preserve the
     * sampled 60 Hz timeline. The extra wait must not accumulate. */
    int blocked = i >= 3 && i <= 15;
    GpuQueue queue = {.count = 1, .times = {tick - (blocked ? 1 : 12)}};
    double due = gpu_pace_after_swap(&p, s, NULL, &queue);
    assert(fabs(due - tick - (blocked ? p.interval * .5 - 1 : 0)) < .001);
    assert(gpu_pace_due(&p, s, due, NULL));
    assert(fabs(p.shown - tick) < .001);
    if (s->quads[row].bounds[1] < s->height && s->quads[row].bounds[3] > 0) {
      assert(s->quads[row].key);
      entered = 1;
    }
    int before = sorts;
    assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
    assert(sorts == before && gpu_renderer_damage(renderer, rect));
    frame(partial);
    assert(gpu_renderer_draw(renderer, s, 0, 1) == 1);
    frame(full);
    assert(!memcmp(partial, full, sizeof full));
    /* Advance both by the same fractional steps for identical rounding. */
    for (size_t j = 0; j < whole->batch_count; j++) {
      whole->batches[j].dirty = 1;
    }
    assert(gpu_scene_move(whole, p.shown, NULL));
    assert(whole->vertex_count == s->vertex_count);
    for (size_t j = 0; j < s->vertex_count / 6; j++) {
      assert(s->quads[j].key == whole->quads[j].key);
    }
  }
  assert(entered);
  gpu_scene_destroy(whole);
  gpu_scene_destroy(s);
  gpu_renderer_destroy(renderer);
  age = 0;
}

/* The last drag capture and the first glide can show the same release point
 * even when the renderer hasn't advanced the drag on its own. */
static void lift_handoff_test(GpuRenderer *renderer) {
  AppFollow follow = {.gesture = 7,
                      .down = 1,
                      .finger = 100,
                      .density = 1,
                      .offset = 55,
                      .most = 400,
                      .way = 1,
                      .friction = GLIDE_FRICTION};
  GpuHold hold = {.finger = {{.gesture = 7,
                              .y = 80,
                              .time = 100,
                              .released = 1,
                              .speed_y = 1000,
                              .slowest = 100}}};
  GpuScene *drag = list_at(100, 55, 1, 1, &follow);
  GpuPace release = {.interval = 16};
  assert(gpu_pace_scene(&release, drag, &hold));
  same_list(renderer, drag, 75);
  gpu_scene_destroy(drag);

  GpuPace p = release;
  GpuScene *curve = list_scene(100, 1, 1);
  assert(!gpu_pace_scene(&p, curve, &hold));
  assert(gpu_pace_next(&p, curve, &hold) == 116);
  GpuQueue queue = {.count = 1, .times = {111}};
  double alarm = gpu_pace_after_swap(&p, curve, &hold, &queue);
  assert(alarm == 119 && gpu_pace_due(&p, curve, alarm, &hold));
  assert(p.shown == 116);
  same_list(renderer, curve, list_place(116));
  gpu_scene_destroy(curve);

  /* A second capture before the alarm must not restart the wait. */
  p = release;
  curve = list_scene(100.25, 1, 1);
  assert(!gpu_pace_scene(&p, curve, &hold));
  gpu_scene_destroy(curve);
  curve = list_scene(100.5, 1, 1);
  assert(!gpu_pace_scene(&p, curve, &hold));
  assert(gpu_pace_next(&p, curve, &hold) == 116);
  gpu_scene_destroy(curve);

  /* A changed position, a different gesture and a stationary replacement
   * must still reach the screen as soon as they arrive. */
  p = release;
  curve = list_at(100, 76, 1, 1, NULL);
  assert(gpu_pace_scene(&p, curve, &hold));
  gpu_scene_destroy(curve);
  p = release;
  curve = list_scene(100, 1, 0);
  assert(gpu_pace_scene(&p, curve, &hold));
  gpu_scene_destroy(curve);
  p = release;
  curve = list_at(116, 75, 1, 1, NULL);
  assert(gpu_pace_scene(&p, curve, &hold));
  gpu_scene_destroy(curve);
  curve = list_scene(100, 1, 1);
  p = release;
  p.interval = 0;
  assert(gpu_pace_scene(&p, curve, &hold));
  p = release;
  GpuHold stopped = hold;
  gpu_hold_add(&stopped, APP_GLIDE_OWNER, 100);
  assert(gpu_pace_scene(&p, curve, &stopped));
  p = release;
  hold.finger[0].released = 0;
  assert(gpu_pace_scene(&p, curve, &hold));
  p = release;
  hold.finger[0].released = 1;
  hold.finger[0].gesture++;
  assert(gpu_pace_scene(&p, curve, &hold));
  gpu_scene_destroy(curve);
}

/* A release handler may repaint the drag at its new origin before the
 * program publishes the glide. The two scenes have different transforms. */
static void release_repaint_test(GpuRenderer *renderer) {
  AppFollow drag = {.gesture = 9,
                    .down = 1,
                    .finger = 108,
                    .density = 1,
                    .offset = 67,
                    .most = 400,
                    .way = 1,
                    .friction = GLIDE_FRICTION};
  GpuHold hold = {.finger = {{.gesture = 9,
                              .y = 100,
                              .time = 100,
                              .released = 1,
                              .speed_y = 400,
                              .slowest = 100}}};
  AppFollow rebased = drag;
  rebased.offset = 75;
  rebased.finger = 100;
  Glide g;
  ui_glide_start(&g, 100, 1, GLIDE_FRICTION, 75, 400, INT_MIN, INT_MAX, 0);
  ui_glide_move(&g, 116);
  assert(g.place > 75);
  GpuPace release;
  /* Both a delayed capture and an on-time one can draw the lift sample. */
  for (int time = 85; time <= 100; time += 15) {
    release = (GpuPace){.interval = 16};
    GpuScene *first = list_at(time, 67, 1, 1, &drag);
    assert(gpu_pace_scene(&release, first, &hold));
    same_list(renderer, first, 75);
    gpu_scene_destroy(first);
    GpuPace p = release;
    GpuScene *next = list_at(100, 75, 1, 1, &rebased);
    assert(!gpu_pace_scene(&p, next, &hold));
    assert(gpu_pace_next(&p, next, &hold) == 116);
    assert(gpu_pace_due(&p, next, 116, &hold));
    same_list(renderer, next, g.place);
    gpu_scene_destroy(next);
  }

  /* Draw motion already in progress, a corrected origin and a stopped list
   * immediately, even if all three arrive in the release interval. */
  GpuPace p = release;
  GpuScene *next = list_at(108, 75, 1, 1, &rebased);
  assert(gpu_pace_scene(&p, next, &hold) && p.offset > 75);
  gpu_scene_destroy(next);
  p = release;
  rebased.offset = 76;
  next = list_at(100, 76, 1, 1, &rebased);
  assert(gpu_pace_scene(&p, next, &hold) && p.offset == 76);
  gpu_scene_destroy(next);
  p = release;
  rebased.offset = rebased.most = 75;
  next = list_at(100, 75, 1, 1, &rebased);
  assert(gpu_pace_scene(&p, next, &hold));
  gpu_scene_destroy(next);
}

/* The runtime and render clocks can date the same tick a fraction apart. */
static void glide_handoff_test(void) {
  GpuPace p = {.interval = 16};
  GpuScene *list = list_scene(100, 1, 1);
  assert(gpu_pace_scene(&p, list, NULL));
  assert(gpu_pace_due(&p, list, 124, NULL) && p.shown == 116);
  GpuScene *replacement = list_scene(116.25, 1, 1);
  assert(!gpu_pace_scene(&p, replacement, NULL));
  /* The new grid is already here. Keep the same interval across the
   * handoff while the captured glide still supplies the next position. */
  assert(p.shown == 116 && gpu_pace_next(&p, replacement, NULL) == 132);
  assert(gpu_pace_due(&p, replacement, 132, NULL) && p.shown == 132);
  assert(gpu_pace_next(&p, replacement, NULL) == 148);
  GpuQueue swaps = {0};
  assert(gpu_pace_after_swap(&p, replacement, NULL, &swaps) == 148);
  swaps.times[swaps.count++] = 135;
  assert(gpu_pace_after_swap(&p, replacement, NULL, &swaps) == 148);
  swaps.times[swaps.count++] = 147;
  assert(gpu_pace_after_swap(&p, replacement, NULL, &swaps) == 155);
  GpuHold stopped = {0};
  gpu_hold_add(&stopped, APP_GLIDE_OWNER, 132);
  assert(!gpu_pace_after_swap(&p, replacement, &stopped, &swaps));
  assert(!gpu_pace_next(&p, replacement, &stopped));
  assert(replacement->motions[0].now.transform[5] < -10);
  gpu_scene_destroy(list);
  gpu_scene_destroy(replacement);

  /* The next tick belongs to the new scene. A stationary update or a
   * newer input sample also needs no wait, even within the same tick. */
  GpuPace advanced = p;
  list = list_scene(148, 1, 1);
  assert(gpu_pace_scene(&p, list, NULL));
  gpu_scene_destroy(list);
  p = advanced;
  list = list_scene(132.25, 1, 0);
  assert(gpu_pace_scene(&p, list, NULL));
  gpu_scene_destroy(list);
  p = advanced;
  AppFollow follow = {.gesture = 2,
                      .down = 1,
                      .finger = 100,
                      .density = 1,
                      .offset = 70,
                      .most = 300,
                      .way = 1};
  GpuHold hold = {.finger = {{.gesture = 2, .y = 80, .time = 133}}};
  list = list_at(132.25, 70, 1, 1, &follow);
  assert(gpu_pace_scene(&p, list, &hold));
  assert(list->motions[0].now.transform[5] == -20);
  gpu_scene_destroy(list);
}

/* One picture for each display frame, never backwards, and quiet at the end. */
static void pace_test(void) {
  GpuPace p = {.interval = 16};
  GpuScene *s = moving_scene(100);
  assert(gpu_pace_scene(&p, s, NULL) && gpu_pace_next(&p, s, NULL) == 124);
  /* Late: the views move on to the display frame. */
  assert(gpu_pace_due(&p, s, 124, NULL) && p.shown == 116);
  /* A wakeup that comes late itself skips the frames it missed. */
  assert(gpu_pace_due(&p, s, 160, NULL) && p.shown == 148);
  /* The late scene waits and is not shown behind what was visible. */
  GpuScene *late = moving_scene(116);
  assert(!gpu_pace_scene(&p, late, NULL) && gpu_pace_next(&p, late, NULL) == 164);
  /* Missing the alarm by a whole tick must advance two steps, even if
   * the second step is still within the usual half-frame grace period. */
  GpuPace delayed = p;
  GpuScene *missed = moving_scene(116);
  assert(gpu_pace_due(&delayed, missed, 181, NULL) && delayed.shown == 180);
  gpu_scene_destroy(missed);
  assert(gpu_pace_due(&p, late, 164, NULL) && p.shown == 164);
  /* A scene in time is shown at once. */
  GpuScene *next = moving_scene(180);
  assert(gpu_pace_scene(&p, next, NULL));
  /* Another value goes on when one is stopped. */
  GpuHold one = {0}, both = {0};
  gpu_hold_add(&one, 3, 186);
  gpu_hold_add(&both, 3, 186);
  gpu_hold_add(&both, 4, 186);
  assert(gpu_scene_moves_until(next, &one) == 280);
  assert(gpu_scene_moves_until(next, &both) == 186);
  /* A stopped view rests at the time it was stopped, and nothing wakes for it. */
  assert(gpu_pace_due(&p, next, 204, &both));
  assert(!gpu_scene_move(next, 186, NULL) && !gpu_pace_next(&p, next, &both));
  assert(!gpu_pace_due(&p, next, 230, &both));
  /* The last places are reached, then it is quiet. */
  gpu_scene_destroy(next);
  next = moving_scene(300);
  assert(gpu_pace_scene(&p, next, NULL));
  int wakes = 0;
  for (double due; (due = gpu_pace_next(&p, next, NULL)); wakes++) {
    gpu_pace_due(&p, next, due, NULL);
  }
  assert(wakes == 7 && !gpu_scene_move(next, 1000, NULL));
  gpu_scene_destroy(s);
  gpu_scene_destroy(late);
  gpu_scene_destroy(next);
}

/* Upright clips confine drawing instead of running for every pixel. */
/* Two page backgrounds below a square. HALVES fills the same area in two parts, which
 * takes the usual way of drawing. */
static GpuScene *covered(unsigned long color, int halves, int start) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  a->bg = 0x123456;
  if (halves) {
    rect(a, 0, 0, 64, 128, 0, color);
    rect(a, 64, 0, 64, 128, 0, color);
  } else {
    rect(a, 0, 0, 128, 128, 0, color ^ 0xffffff);
    rect(a, start, 0, 130, 129, 0, color);
  }
  rect(a, 20, 20, 30, 30, 6, 0xff8000);
  char error[128];
  GpuScene *s = gpu_scene_capture(a, &(GpuCapture){0}, error, sizeof error);
  free(a);
  assert(s);
  return s;
}

static void background_test(GpuRenderer *renderer) {
  /* A snapped page and a clipped panel can both end between device pixels.
   * Neither changes the clear color. A later matching panel must still cover
   * foreground content, and the border of a skipped fill must survive. */
  App *page = calloc(1, sizeof *page);
  assert(page);
  page->w = page->h = 128;
  page->bg = 0xfafafa;
  rect(page, 0, 0, 128, 128, 0, page->bg);
  rect(page, 0, 0, 128, 110, 0, page->bg);
  page->paint[1].clipped = 1;
  page->paint[1].clip = (AppClip){0, 0, 128, 110};
  rect(page, 4, 4, 120, 100, 6, page->bg);
  page->rect[2].border = 4;
  page->rect[2].border_color = 0xff0000;
  rect(page, 8, 8, 60, 60, 0, 0x0000ff);
  rect(page, 32, 32, 60, 60, 0, page->bg);
  char error[128];
  GpuScene *panels =
      gpu_scene_capture(page, &(GpuCapture){.scale = 1.753f}, error, sizeof error);
  assert(panels && panels->vertex_count == 18);
  assert(gpu_renderer_draw(renderer, panels, 0, 1) == 1);
  pixel(5, 50, 255, 0, 0);
  pixel(20, 20, 0, 0, 255);
  pixel(44, 44, 250, 250, 250);
  gpu_scene_destroy(panels);
  free(page);

  static unsigned char one[128 * 128 * 4], two[128 * 128 * 4];
  for (int i = 0; i < 64; i++) {
    unsigned long color = (unsigned long)i * 0x040f1b & 0xffffff;
    GpuScene *fast = covered(color, 0, 0), *usual = covered(color, 1, 0);
    assert(fast->vertex_count == 6 && usual->vertex_count == 18);
    assert(gpu_renderer_draw(renderer, fast, 0, 1) == 1);
    glReadPixels(0, 0, 128, 128, GL_RGBA, GL_UNSIGNED_BYTE, one);
    assert(gpu_renderer_draw(renderer, usual, 0, 1) == 1);
    glReadPixels(0, 0, 128, 128, GL_RGBA, GL_UNSIGNED_BYTE, two);
    assert(!memcmp(one, two, sizeof one));
    gpu_scene_destroy(fast);
    gpu_scene_destroy(usual);
  }
  /* A background that leaves a column free is drawn. */
  GpuScene *part = covered(0x336699, 0, 1);
  assert(part->vertex_count == 12);
  gpu_scene_destroy(part);
  /* Square corners keep their whole cover wherever they fall in a 2x2 pixel quad. The
   * rounded square sends the batch through the antialiasing program, whose
   * derivatives across a corner's diagonal used to dim it on D3D11. */
  for (int k = 0; k < 4; k++) {
    App *a = calloc(1, sizeof *a);
    assert(a);
    a->w = a->h = 128;
    a->bg = 0x123456;
    int x = 32 + (k & 1), y = 32 + (k >> 1), w = 40, h = 40;
    rect(a, x, y, w, h, 0, 0xffb7a5);
    rect(a, 100, 100, 12, 12, 4, 0xff8000);
    char error[128];
    GpuScene *s = gpu_scene_capture(a, &(GpuCapture){0}, error, sizeof error);
    assert(s && gpu_renderer_draw(renderer, s, 0, 1) == 1);
    pixel(x, y, 255, 183, 165);
    pixel(x + w - 1, y, 255, 183, 165);
    pixel(x, y + h - 1, 255, 183, 165);
    pixel(x + w - 1, y + h - 1, 255, 183, 165);
    pixel(x - 1, y - 1, 0x12, 0x34, 0x56);
    pixel(x + w, y + h, 0x12, 0x34, 0x56);
    gpu_scene_destroy(s);
    free(a);
  }
  gpu_renderer_forget(renderer);
}

/* What must stay drawn: covers that let something through, and covers over content. */
static void cover_test(void) {
  enum { WINDOW, SHEER, ABOVE, ROUND, CLIPPED, CASES };

  for (int i = 0; i < CASES; i++) {
    App *a = calloc(1, sizeof *a);
    assert(a);
    a->w = a->h = 128;
    a->bg = i == WINDOW ? STYLE_TRANSPARENT : 0x123456;
    if (i == ABOVE) {
      rect(a, 20, 20, 30, 30, 0, 0xff8000);
    }
    rect(a, 0, 0, 128, 128, i == ROUND ? 12 : 0,
         i == SHEER ? style_background_color(0x102030, 128) : 0x336699);
    if (i == CLIPPED) {
      a->paint[a->npaint - 1].clipped = 1;
      a->paint[a->npaint - 1].clip = (AppClip){0, 0, 100, 100};
    }
    char error[128];
    GpuScene *s = gpu_scene_capture(a, &(GpuCapture){0}, error, sizeof error);
    assert(s && s->vertex_count == (i == ABOVE ? 12 : 6));
    float window[4] = {0x12 / 255.f, 0x34 / 255.f, 0x56 / 255.f, 1};
    for (int k = 0; k < 4; k++) {
      assert(fabsf(s->background[k] - (i == WINDOW ? 0 : window[k])) < .001f);
    }
    gpu_scene_destroy(s);
    free(a);
  }
}

static GpuImage *figure_image;
static float figure_x, figure_w, figure_u, figure_turn;

static int figure_draw(void *user, GpuBuilder *b, const AppImage *im) {
  (void)user;
  (void)im;
  float c = cosf(figure_turn), d = sinf(figure_turn);
  const float turn[6] = {c, d, -d, c, figure_turn > 0 ? 40 : 0, 0};
  int ok = gpu_builder_push(b, turn, NULL) &&
           gpu_builder_image(b, figure_image, figure_x, 11, figure_w, 80, 0, 0xffffffff,
                             figure_u, 0, 1, 1);
  gpu_builder_pop(b);
  return ok;
}

/* A small round figure in a large empty picture. CORNERS puts a nearly invisible
 * pixel in two corners, so the whole picture is drawn. */
static GpuScene *figure(int corners, float x, float w, float u0, float turn) {
  enum { W = 96, H = 64 };

  unsigned char *pixels = calloc(W * H, 4);
  assert(pixels);
  for (int py = 0; py < H; py++) {
    for (int px = 0; px < W; px++) {
      int inside = (px - 40) * (px - 40) + (py - 30) * (py - 30) < 100;
      if (inside) {
        memcpy(pixels + (py * W + px) * 4, (unsigned char[]){px * 2, py, 90, 255}, 4);
      }
    }
  }
  if (corners) {
    /* no alpha and no color that 8 bits can show, but not empty */
    pixels[3] = pixels[(W * H - 1) * 4 + 3] = 1;
  }
  GpuImage *image = gpu_image_create(&(GpuPixels){pixels, W, H, W * 4, 0});
  free(pixels);
  assert(image);
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  char error[128];
  figure_image = image;
  figure_x = x;
  figure_w = w;
  figure_u = u0;
  figure_turn = turn;
  a->nimage = 1;
  a->paint[a->npaint++] = (AppPaint){.kind = PaintImage, .index = 0};
  GpuScene *s =
      gpu_scene_capture(a, &(GpuCapture){.image = figure_draw}, error, sizeof error);
  free(a);
  gpu_image_release(image);
  assert(s && s->vertex_count == 6);
  return s;
}

static void figure_test(GpuRenderer *renderer) {
  static unsigned char one[128 * 128 * 4], two[128 * 128 * 4];
  static const float cases[][4] = {
      {4, 120, 0, 0},    {-30.4f, 171.3f, 0, 0}, {10.25f, 40, 0, 0}, {4, 100, .2f, 0},
      {4, 120, .38f, 0}, {4, 120, 0, .4f},       {7.5f, 63, .1f, 1},
  };
  for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
    const float *c = cases[i];
    GpuScene *small = figure(0, c[0], c[1], c[2], c[3]);
    GpuScene *whole = figure(1, c[0], c[1], c[2], c[3]);
    const float *p = small->quads[0].bounds, *q = whole->quads[0].bounds;
    assert((p[2] - p[0]) * (p[3] - p[1]) < .7f * (q[2] - q[0]) * (q[3] - q[1]));
    assert(gpu_renderer_draw(renderer, small, 0, 1) == 1);
    glReadPixels(0, 0, 128, 128, GL_RGBA, GL_UNSIGNED_BYTE, one);
    assert(gpu_renderer_draw(renderer, whole, 0, 1) == 1);
    glReadPixels(0, 0, 128, 128, GL_RGBA, GL_UNSIGNED_BYTE, two);
    int most = 0, colored = 0;
    for (size_t k = 0; k < sizeof one; k++) {
      int difference = abs(one[k] - two[k]);
      most = difference > most ? difference : most;
      colored += one[k] != one[k % 4];
    }
    assert(most <= 1 && colored > 100);
    gpu_scene_destroy(small);
    gpu_scene_destroy(whole);
  }
  gpu_renderer_forget(renderer);
}

static void clip_test(GpuRenderer *renderer) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 128;
  /* A hidden neighbor as large as the page, as in a carousel. */
  rect(a, -100, 0, 228, 128, 0, 0xff0000);
  a->paint[0].clipped = 1;
  a->paint[0].clip = (AppClip){-128, 0, 128, 128};
  /* Cut between two pixels, then half a pixel further on. */
  rect(a, 0, 0, 128, 128, 0, 0x00ff00);
  a->paint[1].clipped = 1;
  a->paint[1].clip = (AppClip){10, 20, 30, 40};
  a->paint[a->npaint++] = (AppPaint){
      .kind = PaintTransformBegin, .index = 1, .transform = {1, 0, 0, 1, .5f, 0}};
  rect(a, 60, 0, 60, 128, 0, 0x0000ff);
  a->paint[a->npaint - 1].clipped = 1;
  a->paint[a->npaint - 1].clip = (AppClip){70, 20, 30, 40};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintTransformEnd};
  char error[128];
  GpuScene *s = gpu_scene_capture(a, &(GpuCapture){0}, error, sizeof error);
  free(a);
  assert(s && s->batch_count == 3);
  gpu_renderer_viewport(renderer, 128, 128);
  gpu_renderer_forget(renderer);
  int before = draws;
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
  assert(draws == before + 2);
  pixel(5, 5, 0, 0, 0);
  pixel(9, 30, 0, 0, 0);
  pixel(10, 20, 0, 255, 0);
  pixel(39, 59, 0, 255, 0);
  pixel(40, 30, 0, 0, 0);
  pixel(20, 60, 0, 0, 0);
  pixel(69, 30, 0, 0, 0);
  pixel(70, 30, 0, 0, 128);
  pixel(71, 30, 0, 0, 255);
  pixel(99, 30, 0, 0, 255);
  pixel(100, 30, 0, 0, 128);
  pixel(101, 30, 0, 0, 0);
  gpu_scene_destroy(s);
}

/* A GPU on a made-up clock. Its pictures are the times it finishes them. */
static double queue_now, queue_ready;
static int queue_live;

static double queue_clock(void) {
  return queue_now;
}

/* Lines of 4 pixels every 16 stand where app_stretch_source finds them, at both ends
 * and along both axes. What lies outside the box stays, and the last frame has no
 * trace. */
static void stretch_test(GpuRenderer *renderer) {
  App *a = calloc(1, sizeof *a);
  char error[256];
  for (int turn = 0; turn < 5; turn++) {
    int down = turn < 2;
    memset(a, 0, sizeof *a);
    a->w = a->h = 128;
    a->bg = 0x102030;
    rect(a, 0, 0, 128, 8, 0, 0x00ff00);
    for (int i = 0; i < 7; i++) {
      rect(a, down ? 8 : 8 + 16 * i, down ? 8 + 16 * i : 8, down ? 112 : 4,
           down ? 4 : 112, 0, 0xff0000);
    }
    AppClip box = {8, 8, 112, 112};
    float amount = turn == 4 ? 0 : turn % 2 ? -0.03f : 0.03f;
    a->stretch = (AppStretch){
        .from = 1, .to = 8, .down = down, .amount = amount, .box = box, .clip = box};
    GpuScene *s = gpu_scene_capture(a, NULL, error, sizeof error);
    assert(s && gpu_renderer_draw(renderer, s, 0, 0) == 1);
    pixel(4, 4, 0, 255, 0);
    pixel(4, 60, 16, 32, 48);
    int lines = 0, moved = 0;
    for (int at = 0; at < 112; at++) {
      float from = amount ? app_stretch_source(amount, at + .5f, 112) : at + .5f;
      float in = fmodf(from, 16);
      if (from < 0 || from > 112 || fabsf(in - 4) < 1 || in < 1 || in > 15) {
        continue;
      }
      int red = in < 4;
      lines += red;
      moved += red != (at % 16 < 4);
      pixel(down ? 60 : 8 + at, down ? 8 + at : 60, red ? 255 : 16, red ? 0 : 32,
            red ? 0 : 48);
    }
    assert(lines > 10 && (moved > 0) == (amount != 0));
    gpu_scene_destroy(s);
  }
  free(a);
  gpu_renderer_forget(renderer);
}

static int queue_done(void *picture, double wait) {
  double end = *(double *)picture;
  if (end > queue_now + wait) {
    queue_now += wait;
    return 0;
  }
  queue_now = fmax(queue_now, end);
  return 1;
}

static void queue_drop(void *picture) {
  free(picture);
  queue_live--;
}

/* Draws the newest scene of every display frame. Returns how old the oldest scene
 * was when the GPU finished it, once the start has settled. */
static double queue_run(GpuQueue *q, double gpu, int *shown) {
  const double interval = 16, cpu = 4;
  double oldest = 0, last = -1;
  *shown = 0;
  while (queue_now < 4000) {
    gpu_queue_wait(q, interval);
    double scene = floor(queue_now / interval) * interval;
    if (scene <= last) {
      queue_now = scene = last + interval;
    }
    last = scene;
    queue_now += cpu;
    double *picture = malloc(sizeof *picture);
    assert(picture);
    queue_live++;
    queue_ready = *picture = fmax(queue_ready, queue_now) + gpu;
    gpu_queue_add(q, picture);
    if (scene > 2000) {
      oldest = fmax(oldest, *picture - scene);
      ++*shown;
    }
  }
  return oldest;
}

static void queue_picture(GpuQueue *q, double ready) {
  double *picture = malloc(sizeof *picture);
  assert(picture);
  queue_live++;
  *picture = ready;
  gpu_queue_add(q, picture);
}

static void queue_recovery_test(void) {
  GpuQueue q = {.done = queue_done, .drop = queue_drop, .clock = queue_clock};
  queue_now = 0;
  queue_picture(&q, 25);
  queue_picture(&q, 50);
  gpu_queue_wait(&q, 16);
  assert(q.behind && queue_now == 50);
  /* After an idle gap, the newest fence is already signaled. The next frame
   * must overlap GPU work again instead of waiting another 12 ms. */
  queue_picture(&q, 60);
  queue_now = 80;
  gpu_queue_wait(&q, 16);
  queue_picture(&q, 92);
  gpu_queue_wait(&q, 16);
  assert(!q.behind && queue_now == 80);
  gpu_queue_clear(&q);
  /* Two stuck fences share a single patience budget. */
  queue_picture(&q, 1e9);
  queue_picture(&q, 1e9);
  gpu_queue_wait(&q, 16);
  assert(queue_now == 330 && q.behind && !queue_live);
}

static void queue_test(void) {
  int shown;
  GpuQueue q = {.done = queue_done, .drop = queue_drop, .clock = queue_clock};
  /* The GPU keeps up beside the program: every display frame gets its picture. */
  queue_now = queue_ready = 0;
  double age = queue_run(&q, 14, &shown);
  assert(!q.behind && shown >= 124 && age <= 14 + 4);
  /* A slow GPU never starts on a scene that waited behind another one. */
  queue_now = queue_ready = 0;
  gpu_queue_clear(&q);
  age = queue_run(&q, 45, &shown);
  assert(q.behind && shown >= 38 && age <= 45 + 4 + 16);
  /* Once pictures are cheap again, it stops waiting. */
  queue_now = queue_ready = 0;
  gpu_queue_clear(&q);
  age = queue_run(&q, 10, &shown);
  assert(!q.behind && shown >= 124 && age <= 10 + 4);
  /* A picture that never finishes doesn't stop the app. */
  queue_now = 0;
  queue_ready = 1e9;
  queue_run(&q, 10, &shown);
  gpu_queue_clear(&q);
  assert(!queue_live);
}

/* The blur against its definition: the mean of a window that sees zero outside. */
static void blur_test(void) {
  enum { W = 300, H = 41 };

  static unsigned char in[W * H], out[W * H];
  for (int i = 0; i < W * H; i++) {
    in[i] = i / W % 3 ? (unsigned char)(rand() >> 4) : 255;
  }
  for (int radius = 0; radius < 60; radius += 7) {
    for (int vertical = 0; vertical < 2; vertical++) {
      ui_mask_blur(in, out, W, H, radius, vertical);
      for (int i = 0; i < W * H; i++) {
        int x = i % W, y = i / W, sum = radius;
        for (int d = -radius; d <= radius; d++) {
          int at_x = vertical ? x : x + d, at_y = vertical ? y + d : y;
          if (at_x >= 0 && at_y >= 0 && at_x < W && at_y < H) {
            sum += in[at_y * W + at_x];
          }
        }
        assert(out[i] == sum / (2 * radius + 1));
      }
    }
  }
}

/* The shortcut for equal corners gives the same shadow as computing every pixel. */
static void shadow_test(void) {
  static const int sizes[][2] = {{1, 1}, {30, 12}, {31, 90}, {240, 200}};
  static const float scales[] = {1, 1.75f, 2.625f};
  for (int n = 0; n < 4 * 3 * 4; n++) {
    float scale = scales[n / 4 % 3];
    int sheet = n / 12 & 1, w = sizes[n % 4][0], h = sizes[n % 4][1], sw, sh, tw, th;
    BoxShadow s = {.x = 3, .y = -5, .blur = 9, .spread = n / 24 ? -2 : 4};
    UiMaskBox box = {.w = w, .h = h, .opaque = n & 1};
    for (int i = 0; i < 8; i++) {
      box.radius[i] = sheet && i > 3 ? 0 : fminf(10, fminf((float)w, (float)h) / 2);
    }
    unsigned char *quick = ui_mask_shadow(&box, &s, scale, &sw, &sh);
    for (int i = 0; i < 4; i++) {
      box.radius[2 * i] += (float)i * 1e-4f; /* no two corners are equal */
      box.radius[2 * i + 1] += (float)i * 1e-4f;
    }
    unsigned char *whole = ui_mask_shadow(&box, &s, scale, &tw, &th);
    assert(quick && whole && sw == tw && sh == th);
    int middle = 0;
    for (int i = 0; i < sw * sh; i++) {
      assert(abs(quick[i] - whole[i]) <= 1);
      middle += quick[i] != 0;
    }
    assert(middle || !box.opaque);
    /* The last columns and rows mirror the first ones, but for the hole. */
    for (int y = 0; box.opaque && y < sh; y++) {
      for (int x = 0; x < sw / 2; x++) {
        assert(quick[y * sw + x] == quick[y * sw + sw - 1 - x]);
        assert(sheet || quick[y * sw + x] == quick[(sh - 1 - y) * sw + x]);
      }
    }
    free(quick);
    free(whole);
  }
}

/* A curved edge shades each pixel by how much of it the box covers, as browsers
 * antialias it, not in the five steps of four samples. Edges on whole pixels stay
 * sharp. */
static void round_edge_test(void) {
  enum { S = 56 };

  static uint32_t image[S * S];
  AppRect r = {.w = S, .h = S, .color = STYLE_TRANSPARENT};
  r.css_box.active = 1;
  for (int i = 0; i < 4; i++) {
    r.css_box.radius[2 * i] = r.css_box.radius[2 * i + 1] = S / 2;
    r.css_box.shape[i] = 1;
    r.css_box.width[i] = 2;
    r.css_box.style[i] = CSS_BORDER_SOLID;
    r.css_box.color[i] = 0xff2563ebu;
  }
  assert(css_border_raster(&r, 0, 0, S, S, image, S, 0));
  unsigned char seen[256] = {0};
  int steps = 0;
  for (int i = 0; i < S * S; i++) {
    steps += !seen[image[i] >> 24];
    seen[image[i] >> 24] = 1;
  }
  assert(steps > 16);
  assert(image[S / 2] >> 24 >= 250 && !image[0] && !image[S / 2 * S + S / 2]);
  for (int i = 0; i < 8; i++) {
    r.css_box.radius[i] = 0;
  }
  assert(css_border_raster(&r, 0, 0, S, S, image, S, 0));
  for (int i = 0; i < S * S; i++) {
    assert(image[i] == (i % S < 2 || i % S >= S - 2 || i < 2 * S || i >= (S - 2) * S
                            ? 0xff2563ebu
                            : 0));
  }
}

/* A 393px banner at Pixel density spans 1080.75 physical pixels. Snapping
 * its edges must preserve both the gradient and gaps in spaced backgrounds. */
static void snapped_gradient_test(void) {
  CssGradient g = {.angle = 180, .count = 2};
  g.stops[0].color = 0xffff0000;
  g.stops[1].color = 0xff0000ff;
  AppRect r = {
      .w = 1081, .h = 8, .color = STYLE_TRANSPARENT, .background_gradient = &g};
  CssBackgroundPaint *bg = &r.css_box.background;
  bg->size[1] = bg->area[1] = 8;
  bg->area[0] = 1080.75f;
  uint32_t row[1081];
  for (int repeat = 0; repeat < 4; repeat++) {
    bg->repeat[0] = repeat;
    bg->size[0] = repeat == 3 ? 500 : 1080.25f;
    CssGradientPaint paint;
    assert(css_gradient_prepare(&g, bg->size[0], 8, &paint) && paint.axis_x == 0);
    assert(css_border_raster(&r, 0, 3, 1081, 1, row, 1081, 0));
    for (int x = 0; x < 1081; x++) {
      uint32_t pixel;
      assert(css_border_raster(&r, x, 3, 1, 1, &pixel, 1, 0));
      assert(row[x] == pixel);
    }
    assert(row[0] && (repeat != 1 || !row[1080]) && (repeat != 3 || !row[540]));
  }
}

/* Dots and dashes fit each side of a square box as Chrome spaces them: every side
 * starts and ends on a whole dot or dash, so it mirrors end to end. A rounded box
 * starts its one closed line on a dot where the top left corner ends. */
static void broken_border_test(void) {
  enum { W = 106, H = 58 };

  static uint32_t image[W * H];
  for (int style = CSS_BORDER_DOTTED; style <= CSS_BORDER_DASHED; style++) {
    AppRect r = {.w = W, .h = H, .color = STYLE_TRANSPARENT};
    r.css_box.active = 1;
    for (int i = 0; i < 4; i++) {
      r.css_box.width[i] = 6;
      r.css_box.style[i] = (unsigned char)style;
      r.css_box.color[i] = 0xff8899aau;
    }
    assert(css_border_raster(&r, 0, 0, W, H, image, W, 0));
    for (int x = 0; x < W; x++) {
      assert(image[3 * W + x] == image[3 * W + W - 1 - x]);
      assert(image[(H - 4) * W + x] == image[3 * W + x]);
    }
    for (int y = 0; y < H; y++) {
      assert(image[y * W + 3] == image[(H - 1 - y) * W + 3]);
      assert(image[y * W + W - 4] == image[y * W + 3]);
    }
    assert(image[3 * W + 3] == 0xff8899aau && image[3 * W + W - 4] == 0xff8899aau);
    assert(image[(H - 4) * W + 3] == 0xff8899aau);
    for (int i = 0; i < 8; i++) {
      r.css_box.radius[i] = 24;
    }
    assert(css_border_raster(&r, 0, 0, W, H, image, W, 0));
    assert(image[3 * W + 24] == 0xff8899aau);
    if (style == CSS_BORDER_DOTTED) {
      /* Check the phase after two quarter turns, away from the start. */
      for (int i = 0; i < 4; i++) {
        r.css_box.width[i] = 3;
      }
      assert(css_border_raster(&r, 0, 0, W, H, image, W, 0));
      assert(!image[(H - 2) * W + 26]);
      assert(image[(H - 2) * W + 29] == 0xff8899aau);
    }
  }
}

/* Chromium center rows for short spans and uneven end gaps. */
static void dotted_span_test(void) {
  static const struct {
    int width;
    const char *row;
  } cases[] = {{6, "######....."},       {6, "############"}, {6, "######.######"},
               {1, "##.#.#.#"},          {2, "##.##.##"},     {3, "###....###...###"},
               {3, "####...###....####"}};

  uint32_t pixels[32 * 32];
  AppRect r = {.h = 32, .color = STYLE_TRANSPARENT};
  r.css_box.active = 1;
  r.css_box.color[0] = 0xff000000u;
  r.css_box.style[0] = CSS_BORDER_DOTTED;
  feclearexcept(FE_ALL_EXCEPT);
  for (unsigned i = 0; i < sizeof cases / sizeof *cases; i++) {
    int w = (int)strlen(cases[i].row);
    r.w = w;
    r.css_box.width[0] = cases[i].width;
    assert(css_border_raster(&r, 0, 0, w, 32, pixels, 32, 0));
    for (int x = 0; x < w; x++) {
      assert(pixels[32 * (cases[i].width / 2) + x] ==
             (cases[i].row[x] == '#' ? 0xff000000u : 0));
    }
  }
  r.w = 32;
  for (int i = 0; i < 4; i++) {
    r.css_box.width[i] = 6;
    r.css_box.style[i] = CSS_BORDER_DOTTED;
    r.css_box.color[i] = 0xff000000u;
    r.css_box.shape[i] = 1;
    r.css_box.radius[2 * i] = r.css_box.radius[2 * i + 1] = 2;
  }
  assert(css_border_raster(&r, 0, 0, 32, 32, pixels, 32, 0));
  assert(pixels[3 * 32 + 28] == 0xff000000u);
  /* A rounded corner shares a path with collapsed and square corners. */
  r.css_box.radius[0] = r.css_box.radius[1] = 12;
  r.css_box.radius[2] = 0;
  assert(css_border_raster(&r, 0, 0, 32, 32, pixels, 32, 0));
  assert(pixels[3 * 32 + 12] == 0xff000000u);
  assert(!fetestexcept(FE_DIVBYZERO | FE_INVALID));
}

/* A box drawn at once has the pixels of the same box drawn in small tiles. */
static void border_tile_test(void) {
  enum { W = 90, H = 60 };

  static uint32_t whole[W * H], tile[W * H];
  for (int style = CSS_BORDER_DOTTED; style <= CSS_BORDER_OUTSET; style++) {
    for (int n = 0; n < 12; n++) {
      AppRect r = {.w = W, .h = H, .color = n % 3 ? 0x336699 : STYLE_TRANSPARENT};
      r.css_box.active = 1;
      for (int i = 0; i < 4; i++) {
        r.css_box.radius[2 * i] = (float)(n * (i + 1));
        r.css_box.radius[2 * i + 1] = (float)(n * 3);
        r.css_box.shape[i] = n % 4 ? 1 : -.5f;
        r.css_box.width[i] = (float)((n + i) % 5);
        r.css_box.style[i] = (unsigned char)style;
        r.css_box.color[i] = n % 2 ? 0x80cc4422u : 0xff22cc44u;
      }
      assert(css_border_raster(&r, 0, 0, W, H, whole, W, n % 2));
      for (int y = 0; y < H; y += 7) {
        for (int x = 0; x < W; x += 11) {
          unsigned w = W - x < 11 ? W - x : 11, h = H - y < 7 ? H - y : 7;
          assert(css_border_raster(&r, x, y, w, h, tile + y * W + x, W, n % 2));
        }
      }
      assert(!memcmp(whole, tile, sizeof whole));
    }
  }
}

/* A row of a gradient has the colors of its pixels sampled one by one. */
static void test_gradient_rows(void) {
  uint32_t row[700];
  srand(7);
  for (int round = 0; round < 3000; round++) {
    CssGradient g = {.angle = rand() % 720, .count = 2 + rand() % 4};
    g.kind = round % 8 == 7;
    g.repeating = round % 9 == 8;
    g.linear_light = round % 5 == 4;
    for (unsigned i = 0; i < g.count; i++) {
      g.stops[i].color = (uint32_t)rand() << 1 ^ (uint32_t)rand();
      if (round % 3 && i) {
        g.stops[i].color = g.stops[0].color ^ (0x00070503u * i);
      }
      if (round % 4 == 3) {
        g.stops[i].positioned = 1;
        g.stops[i].position = (CssNumeric){.value = rand() % 300, .unit = CSS_NUM_PX};
      }
    }
    CssBackgroundPaint b = {.repeat = {rand() % 4, rand() % 4}};
    for (int i = 0; i < 2; i++) {
      b.area[i] = 50 + rand() % 900;
      b.size[i] = round % 2 ? b.area[i] : 20 + rand() % 400;
      b.offset[i] = round % 2 ? 0 : rand() % 50 - 25;
      b.origin[i] = rand() % 3;
    }
    CssGradientPaint paint;
    assert(css_gradient_prepare(&g, b.size[0], b.size[1], &paint));
    double x = rand() % 40 + .5, y = rand() % 200 + .5;
    unsigned count = 1 + rand() % 700;
    css_background_row(&b, &paint, x, y, count, row);
    for (unsigned i = 0; i < count; i++) {
      assert(row[i] == css_background_sample(&b, &paint, x + i, y));
    }
  }
}

int main(void) {
  test_gradient_rows();
  snapshot_test();
  failure_test();
  scrolled_grid_test();
  scrolled_edge_test();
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
         surface_attrs[] = {EGL_WIDTH, 256, EGL_HEIGHT, 256, EGL_NONE};
  EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, context_attrs);
  EGLSurface surface = eglCreatePbufferSurface(display, config, surface_attrs);
  assert(eglMakeCurrent(display, surface, surface, context));
  printf("GPU test GLES: %s / %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));
  group_clips_test();
  address_reuse_test();
  App *a = scene_app();
  GpuCapture capture = {
      .text = text, .image = image, .retain_three = retain, .release_three = release};
  char error[512];
  GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
  if (!s) {
    fprintf(stderr, "capture: %s\n", error);
    abort();
  }
  assert(retained == released + 1);
  assert(s->texture_count == 3);
  assert(gpu_scene_batch_count(s) == 8);
  for (size_t i = 0; i < s->texture_count; i++) {
    assert(s->textures[i].image ||
           (s->textures[i].width == 1024 && s->textures[i].height < 64));
  }
  a->rect[0].color = 0x00ff00;
  free(a);
  GpuRenderHost host = {.three = three};
  GpuRenderer *renderer = gpu_renderer_create(&host, error, sizeof error);
  if (!renderer) {
    fprintf(stderr, "create: %s\n", error);
    abort();
  }
  three_width = 12;
  if (gpu_renderer_draw(renderer, s, 0, 0) != 1) {
    fprintf(stderr, "draw: %s\n", gpu_renderer_error(renderer));
    abort();
  }
  pixel(20, 20, 255, 0, 0);
  pixel(4, 4, 0, 0, 0);
  pixel(52, 7, 255, 255, 255);
  pixel(60, 7, 255, 255, 255);
  pixel(72, 7, 0, 0, 255);
  pixel(105, 10, 0, 255, 0);
  pixel(6, 65, 128, 0, 0);
  pixel(18, 65, 128, 0, 0);
  pixel(90, 60, 0, 0, 0);
  pixel(100, 70, 255, 0, 0);
  pixel(35, 95, 255, 0, 0);
  pixel(4, 95, 0, 0, 0);
  assert(three_draws == 1);
  int previous_draws = draws, previous_uploads = uploads;
  glEnable(0xdead);
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 0);
  assert(glGetError() == GL_INVALID_ENUM);
  assert(draws == previous_draws && uploads == previous_uploads);
  assert(gpu_renderer_draw(renderer, s, 0, 1) == 1);
  assert(uploads == previous_uploads);
  assert(three_draws == 2);
  int previous_textures = textures;
  App *again = scene_app();
  GpuScene *same = gpu_scene_capture(again, &capture, error, sizeof error);
  free(again);
  assert(same && gpu_renderer_draw(renderer, same, 0, 0) == 1);
  assert(textures == previous_textures && uploads == previous_uploads + 1);
  pixel(72, 7, 0, 0, 255);
  gpu_scene_destroy(s);
  s = same;
  gpu_renderer_viewport(renderer, 256, 256);
  three_width = 24;
  previous_uploads = uploads;
  assert(gpu_renderer_draw(renderer, s, 0, 0) == 1);
  assert(uploads == previous_uploads);
  unsigned char physical[4];
  glReadPixels(40, 215, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, physical);
  assert(physical[0] == 255 && physical[1] == 0);
  gpu_renderer_forget(renderer);
  gpu_scene_destroy(s);
  assert(released == retained);
  /* At 2x display scale an explicit ratio replaces that scale. The displayed
   * 12x12 quad still covers 24x24 pixels, even with an opaque host handle. */
  App *scaled = scene_app();
  scaled->image[1].scene_dpr = .55f;
  s = gpu_scene_capture(scaled, &capture, error, sizeof error);
  three_width = 7;
  assert(s && gpu_renderer_draw(renderer, s, 0, 1) == 1);
  glReadPixels(223, 222, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, physical);
  assert(physical[0] == 0 && physical[1] == 255);
  glReadPixels(224, 222, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, physical);
  assert(physical[1] == 0);
  gpu_renderer_forget(renderer);
  gpu_scene_destroy(s);
  scaled->image[1].scene_dpr = NAN;
  assert(!gpu_scene_capture(scaled, &capture, error, sizeof error));
  scaled->image[1].scene_dpr = -1;
  assert(!gpu_scene_capture(scaled, &capture, error, sizeof error));
  scaled->image[1].scene_dpr = 1e12f;
  s = gpu_scene_capture(scaled, &capture, error, sizeof error);
  assert(s && gpu_renderer_draw(renderer, s, 0, 1) < 0);
  gpu_renderer_forget(renderer);
  gpu_scene_destroy(s);
  free(scaled);
  assert(released == retained);
  /* Recycled scene storage must get a fresh id so the renderer never skips it. */
  App *first_recycle = calloc(1, sizeof *first_recycle);
  first_recycle->w = 64;
  first_recycle->h = 64;
  first_recycle->bg = 0x102030;
  GpuScene *recycled_a =
      gpu_scene_capture(first_recycle, &capture, error, sizeof error);
  assert(recycled_a && gpu_renderer_draw(renderer, recycled_a, 0, 0) == 1);
  assert(gpu_renderer_draw(renderer, recycled_a, 0, 0) == 0);
  gpu_scene_destroy(recycled_a);
  first_recycle->bg = 0x405060;
  GpuScene *recycled_b =
      gpu_scene_capture(first_recycle, &capture, error, sizeof error);
  assert(recycled_b && gpu_renderer_draw(renderer, recycled_b, 0, 0) == 1);
  gpu_scene_destroy(recycled_b);
  free(first_recycle);
  gpu_renderer_forget(renderer);
  image_test(renderer);
  css_test(renderer);
  large_css_test(renderer);
  border_scale_test(renderer);
  box_tiles_test(renderer);
  outline_scale_test(renderer);
  shadow_parts_test(renderer);
  round_fill_test(renderer);
  round_coverage_test(renderer);
  unequal_scale_test(renderer);
  gauge_test(renderer);
  button_test(renderer);
  glyph_image_test(renderer);
  refill_test();
  clip_test(renderer);
  background_test(renderer);
  cover_test();
  blur_test();
  shadow_test();
  snapped_gradient_test();
  round_edge_test();
  border_tile_test();
  broken_border_test();
  dotted_span_test();
  figure_test(renderer);
  move_test(renderer);
  slide_test(renderer);
  for (rounded = 0; rounded < 2; rounded++) {
    list_test(renderer);
    follow_test(renderer);
    reach_test(renderer);
    caught_pixels_test(renderer);
    reversal_test(renderer);
  }
  stretch_test(renderer);
  scrollbar_fade_test(renderer);
  list_cadence_test();
  pace_test();
  lift_handoff_test(renderer);
  release_repaint_test(renderer);
  glide_handoff_test();
  queue_test();
  queue_recovery_test();
  gpu_renderer_destroy(renderer);
  shared_clip_test();
  sliding_images_test();
  thumbnail_reserve_test(1);
  thumbnail_reserve_test(0);
  thumbnail_budget_test(160, 90);
  thumbnail_budget_test(128, 128);
  sliding_grid_test();
  grid_texture_test();
  renewable_test();
  distance_test();
  damage_test();
  eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroySurface(display, surface);
  eglDestroyContext(display, context);
  eglTerminate(display);
  puts("gpu_scene_test: passed immutable capture, batching, glyph atlas, textures, "
       "rounded/ellipse clips, opacity, transform, shadow, CSS boxes, buttons, partial "
       "redraw, glyph "
       "pages, Three, "
       "density, "
       "shared images, idle submission "
       "and views that move on");
  return 0;
}
