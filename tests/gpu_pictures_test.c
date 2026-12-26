/* The pictures of an app, with a decoder made up here and a real renderer. */
#include "platform/gpu/internal.h"
#include "ui/image_draw.h"
#include "platform/gpu/pictures.h"
#include "platform/gpu/renderer.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
  int w, h, broken;
  unsigned char color[4];
  int left, right; /* columns that are empty */
} File;

static struct {
  int job;
  File file;
} queue[128];

static int queued, decoded, reduced, no_memory, hands_over, results[16], woken;

static void decode_wanted(int job, const File *file) {
  reduced = gpu_picture_reduce(job, file->w, file->h);
  if (file->broken || !reduced) {
    gpu_picture_done(job, NULL);
    return;
  }
  decoded++;
  int w = file->w / reduced, h = file->h / reduced;
  unsigned char *pixels = calloc((size_t)w * h, 4);
  assert(pixels);
  for (int y = 0; y < h; y++) {
    for (int x = file->left / reduced; x < w - file->right / reduced; x++) {
      memcpy(pixels + ((size_t)y * w + x) * 4, file->color, 4);
    }
  }
  if (hands_over) {
    gpu_picture_take(job, pixels, w, h);
    return;
  }
  gpu_picture_done(job, &(GpuPixels){pixels, w, h, (size_t)w * 4, 0});
  free(pixels);
}

static void decode(int job, const File *file) {
  if (gpu_picture_wanted(job)) {
    decode_wanted(job, file);
  }
}

static int start(int job, const AppImage *source, int now) {
  File file;
  assert(source->length == sizeof file);
  memcpy(&file, source->bytes, sizeof file);
  if (no_memory) {
    return 0;
  }
  if (now) {
    decode(job, &file);
  } else {
    queue[queued].job = job;
    queue[queued++].file = file;
  }
  return 1;
}

/* What the workers do while nobody looks. Returns whether a new scene is wanted. */
static int work_off(void) {
  for (int i = 0; i < queued; i++) {
    decode(queue[i].job, &queue[i].file);
  }
  queued = 0;
  return gpu_pictures_collect();
}

static void result(void *host, int id, int ok) {
  (void)host;
  results[id] = ok ? 1 : -1;
}

static int capture_image(void *user, GpuBuilder *b, const AppImage *image) {
  (void)user;
  return image->bytes ? gpu_picture_capture(b, image) : gpu_picture_missing(b, image);
}

static GpuRenderer *renderer;
static GpuScene *scene;
static App *app;

static void clear(void) {
  memset(app, 0, sizeof *app);
  app->w = app->h = 128;
}

static AppImage *add(int id, const File *file, int x, int y, int size) {
  AppImage *image = &app->image[app->nimage];
  *image = (AppImage){.bytes = (const unsigned char *)file,
                      .length = sizeof *file,
                      .mime = "image/test",
                      .resource = id,
                      .result = id < 0 ? result : NULL,
                      .x = x,
                      .y = y,
                      .w = size,
                      .h = size};
  app->paint[app->npaint++] = (AppPaint){.kind = PaintImage, .index = app->nimage++};
  return image;
}

/* A scene of the app at SCALE, on the display if SHOWN. */
static GpuScene *capture_scene(float scale, int shown) {
  char error[128];
  gpu_pictures_begin(app, scale, shown);
  GpuCapture capture = {.image = capture_image, .scale = scale};
  GpuScene *next = gpu_scene_capture(app, &capture, error, sizeof error);
  assert(next);
  gpu_pictures_end(app);
  return next;
}

static void show(float scale, int shown) {
  GpuScene *next = capture_scene(scale, shown);
  if (!shown) {
    gpu_scene_destroy(next);
    return;
  }
  if (gpu_renderer_draw(renderer, next, 0, 0) < 0) {
    fprintf(stderr, "%s\n", gpu_renderer_error(renderer));
    abort();
  }
#if ZIRAN_ANDROID_FRAME_TIMING
  const uint64_t *t = gpu_renderer_upload_times(renderer);
  assert(t[GPU_UPLOAD_START] && t[GPU_UPLOAD_START] <= t[GPU_TABLE_MATCHED]);
  assert(t[GPU_TABLE_MATCHED] <= t[GPU_OLD_RETIRED]);
  assert(t[GPU_OLD_RETIRED] <= t[GPU_IMMEDIATE_READY]);
  assert(t[GPU_IMMEDIATE_READY] <= t[GPU_TRANSFERS_DONE]);
  assert(t[GPU_TRANSFERS_DONE] <= t[GPU_TEXTURES_READY]);
  for (int i = GPU_CREATE_START; i <= GPU_REFILL_START; i += 2) {
    assert(!t[i] || t[i] >= t[GPU_OLD_RETIRED]);
    assert(t[i] <= t[i + 1] && t[i + 1] <= t[GPU_TRANSFERS_DONE]);
  }
  assert(t[GPU_TEXTURES_READY] <= t[GPU_VERTICES_READY]);
#endif
  gpu_scene_destroy(scene);
  scene = next;
  gpu_renderer_sweep(renderer);
}

/* The color at X, Y of the scene, which fills the 256 pixels of the surface. */
static void pixel(int x, int y, int r, int g, int b) {
  unsigned char p[4];
  glReadPixels(x * 2, 255 - y * 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
  if (abs(p[0] - r) > 2 || abs(p[1] - g) > 2 || abs(p[2] - b) > 2) {
    fprintf(stderr, "%d,%d is %d %d %d, not %d %d %d\n", x, y, p[0], p[1], p[2], r, g,
            b);
    abort();
  }
}

static int textures, fail_texture, error_checks;
GLenum __real_glGetError(void);

GLenum __wrap_glGetError(void) {
  error_checks++;
  return __real_glGetError();
}

void __real_glTexStorage2D(GLenum, GLsizei, GLenum, GLsizei, GLsizei);

void __wrap_glTexStorage2D(GLenum target, GLsizei levels, GLenum format, GLsizei w,
                           GLsizei h) {
  assert(levels == 1 && format == GL_RGBA8);
  textures++;
  if (textures == fail_texture) {
    w = -1;
  }
  __real_glTexStorage2D(target, levels, format, w, h);
}

void __real_glTexImage2D(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum,
                         const void *);

void __wrap_glTexImage2D(GLenum t, GLint l, GLint i, GLsizei w, GLsizei h, GLint b,
                         GLenum f, GLenum y, const void *p) {
  textures++;
  if (textures == fail_texture) {
    w = -1;
  }
  __real_glTexImage2D(t, l, i, w, h, b, f, y, p);
}

static void restart(size_t idle) {
  gpu_pictures_close();
  gpu_pictures_open(&(GpuPictureHost){.decode = start, .idle = idle});
  queued = decoded = no_memory = 0;
  memset(results, 0, sizeof results);
  clear();
}

static const File red = {.w = 400, .h = 400, .color = {255, 0, 0, 255}};
static const File green = {.w = 400, .h = 400, .color = {0, 255, 0, 255}};
static const File blue = {.w = 400, .h = 400, .color = {0, 0, 255, 255}};
static const File broken = {.w = 10, .h = 10, .broken = 1};

/* A driver error on the middle image leaves all three pictures retryable.
 * The repeated first picture shares one transfer with its other quad. */
static void retry_batch(void) {
  restart(0);
  add(1, &red, 0, 0, 32);
  add(2, &green, 32, 0, 32);
  add(3, &blue, 64, 0, 32);
  add(1, &red, 96, 0, 32);
  GpuScene *next = capture_scene(1, 1);
  assert(next->texture_count == 3);
  int before = textures, checks = error_checks;
  fail_texture = before + 2;
  assert(gpu_renderer_draw(renderer, next, 0, 1) == -1);
  assert(strstr(gpu_renderer_error(renderer), "texture upload failed"));
  assert(textures == before + 3 && error_checks == checks + 1);
  for (int i = 0; i < 3; i++) {
    assert(next->textures[i].image->pixels);
  }
  fail_texture = 0;
  assert(gpu_renderer_draw(renderer, next, 0, 1) == 1);
  /* One check for all uploads and one for the draw. */
  assert(textures == before + 6 && error_checks == checks + 3);
  for (int i = 0; i < 3; i++) {
    assert(!next->textures[i].image->pixels);
  }
  pixel(16, 16, 255, 0, 0);
  pixel(48, 16, 0, 255, 0);
  pixel(80, 16, 0, 0, 255);
  pixel(112, 16, 255, 0, 0);
  gpu_scene_destroy(next);
}

/* A failed upload on a later pose must invalidate the fast match, even
 * though the capture and all texture identities are still the same. */
static void retry_reveal(void) {
  restart(0);
  gpu_renderer_trim(renderer);
  AppPose poses[] = {{100, {1, 0, 0, 1, 0, 0}, 1}, {200, {1, 0, 0, 1, 0, -150}, 1}};
  AppSlide slide = {.to = 2,
                    .port = {0, 0, 128, 128},
                    .count = 2,
                    .pose = poses,
                    .follow = {.down = 1, .most = 150}};
  AppAhead ahead = {.time = 100, .slides = 1, .slide = &slide};
  app->ahead = &ahead;
  add(1, &red, 0, 0, 64);
  add(2, &blue, 0, 150, 64);
  show(1, 1);
  work_off();
  show(1, 1);
  assert(scene->texture_count == 2 && scene->textures[1].image->pixels);
  assert(gpu_scene_move(scene, 200, NULL));
  int before = textures;
  fail_texture = before + 1;
  assert(gpu_renderer_draw(renderer, scene, 0, 0) == -1);
  assert(scene->textures[1].image->pixels);
  fail_texture = 0;
  assert(gpu_renderer_draw(renderer, scene, 0, 0) == 1);
  assert(textures == before + 2 && !scene->textures[1].image->pixels);
  pixel(32, 32, 0, 0, 255);
  clear();
  show(1, 1);
}

/* Gliding a captured row into view must not require a new upload if the
 * renderer had time to transfer it after the preceding swap. */
static void prepare_reveal(int direction) {
  restart(0);
  gpu_renderer_trim(renderer);
  AppPose poses[] = {{100, {1, 0, 0, 1, 0, 0}, 1},
                     {200, {1, 0, 0, 1, 0, -150 * direction}, 1}};
  AppSlide slide = {.to = 3,
                    .port = {0, 0, 128, 128},
                    .count = 2,
                    .pose = poses,
                    .follow = {.down = 1, .most = 150}};
  AppAhead ahead = {.time = 100, .slides = 1, .slide = &slide};
  app->ahead = &ahead;
  add(1, &red, 0, 0, 64);
  add(2, &blue, 0, 150 * direction, 64);
  add(3, &green, 64, 150 * direction, 64);
  show(1, 1);
  work_off();
  show(1, 1);
  assert(scene->texture_count == 3 && scene->textures[1].image->pixels);
  assert(!gpu_renderer_prepare_reveal(renderer, scene, 105));
  fail_texture = textures + 1;
  assert(!gpu_renderer_prepare_reveal(renderer, scene, 165));
  assert(scene->textures[1].image->pixels);
  fail_texture = 0;
  assert(gpu_renderer_prepare_reveal(renderer, scene, 165));
  assert(gpu_renderer_prepare_reveal(renderer, scene, 165));
  assert(!gpu_renderer_prepare_reveal(renderer, scene, 165));
  pixel(32, 32, 255, 0, 0);
  int before = textures;
  assert(gpu_scene_move(scene, 200, NULL));
  assert(gpu_renderer_draw(renderer, scene, 0, 0) == 1);
  assert(textures == before);
#if ZIRAN_ANDROID_FRAME_TIMING
  const uint64_t *marks = gpu_renderer_upload_times(renderer);
  assert(!marks[GPU_CREATE_START] && !marks[GPU_REFILL_START]);
#endif
  pixel(32, 32, 0, 0, 255);
  pixel(96, 32, 0, 255, 0);
  clear();
  show(1, 1);
}

static void replace_picture(AppImage *image, int resource, const File *file) {
  gpu_picture_gone(image->resource);
  image->resource = resource;
  image->bytes = (const unsigned char *)file;
  show(1, 1);
  pixel(32, 32, file->color[0], file->color[1], file->color[2]);
}

/* The next row is waiting for upload. A live reference protects the first
 * picture until it is released, then a new picture can reuse its storage. */
static void recycling(void) {
  restart(0);
  AppPose pose[] = {{100, {1, 0, 0, 1, 0, 0}, 1}, {800, {1, 0, 0, 1, 0, -150}, 1}};
  AppSlide slide = {.to = 2,
                    .port = {0, 0, 128, 128},
                    .count = 2,
                    .pose = pose,
                    .follow = {.down = 1, .most = 150}};
  AppAhead ahead = {.time = 100, .slides = 1, .slide = &slide};
  app->ahead = &ahead;
  AppImage *front = add(1, &red, 0, 0, 64);
  add(2, &blue, 0, 150, 64);
  show(1, 1);
  work_off();
  show(1, 1);
  assert(scene->texture_count == 2 && scene->textures[1].image->pixels);
  pixel(32, 32, 255, 0, 0);
  GpuImage *held = scene->textures[0].image;
  gpu_image_retain(held);
  int before = textures;
  replace_picture(front, 3, &green);
  assert(textures == before + 1 && gpu_image_usable(held));

  gpu_image_release(held);
  gpu_renderer_sweep(renderer);
  replace_picture(front, 4, &blue);
#if ZIRAN_ANDROID_FRAME_TIMING
  const uint64_t *marks = gpu_renderer_upload_times(renderer);
  assert(marks[GPU_VERTICES_READY] &&
         marks[GPU_REGIONS_DRAWN] >= marks[GPU_VERTICES_READY]);
  assert(marks[GPU_REFILL_START]);
  assert(!gpu_renderer_upload_times(renderer)[GPU_CREATE_START]);
#endif
  assert(textures == before + 1);

  File narrow = green;
  narrow.w = 80;
  replace_picture(front, 5, &narrow);
#if ZIRAN_ANDROID_FRAME_TIMING
  assert(!gpu_renderer_upload_times(renderer)[GPU_REFILL_START]);
  assert(gpu_renderer_upload_times(renderer)[GPU_CREATE_START]);
#endif
  assert(textures == before + 2);
  gpu_renderer_trim(renderer);
  replace_picture(front, 6, &red);
  assert(textures == before + 3);
  clear();
  show(1, 1);
}

/* Let three equally sized thumbnails retire on successive sweeps. The
 * renderer should reuse the oldest available storage first, including
 * when several uploads happen in the same frame. */
static void oldest_storage_first(void) {
  restart(0);
  show(1, 1);
  gpu_renderer_trim(renderer);
  AppPose poses[] = {{100, {1, 0, 0, 1, 0, 0}, 1}, {200, {1, 0, 0, 1, 0, -20}, 1}};
  AppSlide slide = {.to = 3, .port = {0, 0, 128, 128}, .count = 2, .pose = poses};
  AppAhead ahead = {.time = 100, .slides = 1, .slide = &slide};
  app->ahead = &ahead;
  for (int i = 0; i < 3; i++) {
    add(i + 1, &red, 32 * i, 0, 32);
  }
  show(1, 1);
  GLint ids[3];
  for (int pass = 0; pass < 2; pass++) {
    GpuImage *images[3];
    for (int i = 0; i < 3; i++) {
      images[i] = gpu_image_take(calloc(23 * 31, 4), 23, 31, 0);
      gpu_image_renewable(images[i]);
      assert(gpu_renderer_prepare_tile(renderer, images[i]));
      GLint id;
      glGetIntegerv(GL_TEXTURE_BINDING_2D, &id);
      assert(id);
      if (!pass) {
        ids[i] = id;
      } else {
        assert(id == ids[i]);
      }
    }
    for (int i = 0; i < 3; i++) {
      gpu_image_release(images[i]);
      gpu_renderer_sweep(renderer);
    }
  }
  clear();
  show(1, 1);
}

/* When a fling crosses a whole row, its successor may be entirely visible.
 * The old scene releases its texture only after that successor was drawn. */
static void moving_recycling(void) {
  restart(0);
  gpu_renderer_trim(renderer);
  AppPose poses[] = {{100, {1, 0, 0, 1, 0, 0}, 1}, {200, {1, 0, 0, 1, 0, -20}, 1}};
  AppSlide slide = {.to = 1, .port = {0, 0, 128, 128}, .count = 2, .pose = poses};
  AppAhead ahead = {.time = 100, .slides = 1, .slide = &slide};
  app->ahead = &ahead;
  AppImage *front = add(1, &red, 0, 0, 64);
  show(1, 1);
  assert(scene->motion_count == 1 && scene->texture_count == 1);
  replace_picture(front, 2, &green);
  int before = textures;
  replace_picture(front, 3, &blue);
  assert(textures == before);
  gpu_renderer_trim(renderer);
  replace_picture(front, 4, &red);
  assert(textures == before + 1);
  /* The first stationary frame consumes the last spare. It must not
   * reserve another slot once all its uploads are complete. */
  app->ahead = NULL;
  replace_picture(front, 5, &blue);
  assert(textures == before + 1);
  replace_picture(front, 6, &green);
  assert(textures == before + 2);
}

/* Pictures of the program are there at once, others when a worker has them, and a
 * sharper one replaces what shows without a gap. */
static void sizes(void) {
  restart(1 << 20);
  add(1, &red, 0, 0, 50);
  add(-2, &green, 60, 0, 50);
  show(2, 1);
  assert(decoded == 1 && reduced == 4 && queued == 1);
  pixel(25, 25, 255, 0, 0);
  pixel(85, 25, 0, 0, 0);
  assert(work_off() && decoded == 2 && reduced == 4 && !results[2]);
  int before = textures;
  show(2, 1);
  assert(results[2] == 1 && textures == before + 1 && !queued);
  pixel(85, 25, 0, 255, 0);
  /* The same picture twice, and one size larger. */
  add(-2, &green, 0, 60, 20);
  show(2, 1);
  assert(!queued && textures == before + 1);
  pixel(10, 70, 0, 255, 0);
  app->image[1].w = app->image[1].h = 68;
  show(2, 1);
  pixel(85, 25, 0, 255, 0);
  assert(queued == 1 && work_off() && reduced == 2);
  show(2, 1);
  app->image[1].w = app->image[1].h = 110;
  app->image[1].x = 10;
  show(2, 1);
  assert(queued == 1);
  pixel(85, 25, 0, 255, 0);
  assert(work_off() && reduced == 1);
  show(2, 1);
  pixel(85, 25, 0, 255, 0);
  assert(!queued && textures == before + 3);
  /* Smaller again: what is there serves. */
  app->image[1].w = app->image[1].h = 20;
  show(2, 1);
  show(1, 1);
  assert(!queued && textures == before + 3);
}

/* Place one image via both the direct and the cached renderer. The direct
 * provider supplies a half-size decode with the original crop coordinates. */
static int direct_picture(void *user, GpuBuilder *b, const AppImage *image) {
  return image_draw(b, user, image);
}

static void placement(void) {
  static const File stripe = {.w = 160, .h = 80, .left = 80, .color = {255, 0, 0, 255}};
  unsigned char *pixels = calloc(80 * 40, 4);
  assert(pixels);
  for (int i = 0; i < 80 * 40; i++) {
    if (i % 80 >= 40) {
      memcpy(pixels + i * 4, stripe.color, 4);
    }
  }
  GpuImage *direct = gpu_image_take(pixels, 80, 40, 0);
  assert(direct);
  restart(0);
  AppImage *image = add(1, &stripe, 0, 0, 120);
  image->natural_w = 160;
  image->natural_h = 80;
  image->sx = 40;
  image->sw = 120;
  image->sh = 80;
  for (int cover = 0; cover <= 1; cover++) {
    image->object_fit = cover ? OBJECT_COVER : OBJECT_CONTAIN;
    image->object_x = 50;
    image->object_y = 75;
    for (int cached = 0; cached <= 1; cached++) {
      if (cached) {
        show(1, 1);
      } else {
        char error[128];
        GpuCapture capture = {.image = direct_picture, .user = direct, .scale = 1};
        GpuScene *draw = gpu_scene_capture(app, &capture, error, sizeof error);
        assert(draw && gpu_renderer_draw(renderer, draw, 0, 0) >= 0);
        gpu_scene_destroy(draw);
      }
      /* Contain puts the stripe at x=40, y=30..110. Cover centers the
       * cropped 80-pixel square and moves its red edge to x=30. */
      pixel(25, 60, 0, 0, 0);
      pixel(35, 60, cover ? 255 : 0, 0, 0);
      pixel(50, 25, cover ? 255 : 0, 0, 0);
      pixel(50, 35, 255, 0, 0);
      pixel(50, 115, cover ? 255 : 0, 0, 0);
    }
  }
  gpu_image_release(direct);
}

/* A picture that can't be read, and no memory for one. */
static void failures(void) {
  restart(1 << 20);
  add(-3, &broken, 0, 0, 20);
  show(1, 1);
  assert(work_off());
  show(1, 1);
  assert(results[3] == -1 && !queued);
  show(1, 1);
  assert(!queued);
  no_memory = 1;
  add(-4, &green, 30, 0, 20);
  show(1, 1);
  no_memory = 0;
  show(1, 1);
  assert(queued == 1 && work_off());
  show(1, 1);
  pixel(40, 10, 0, 255, 0);
  clear();
  add(5, &broken, 0, 0, 20);
  char error[128];
  gpu_pictures_begin(app, 1, 1);
  assert(!gpu_scene_capture(app, &(GpuCapture){.image = capture_image}, error,
                            sizeof error));
  assert(!strcmp(gpu_pictures_error(), "cannot decode image resource 5"));
}

/* Far away nothing is decoded, near by it is before it shows, and pictures that
 * scrolled away go. */
static void far(void) {
  enum { Rows = 60, Count = Rows * 3 };

  static File files[Count];
  restart(1 << 20);
  for (int i = 0; i < Count; i++) {
    files[i] = green;
    add(-1 - i, &files[i], i % 3 * 40, i / 3 * 64, 38)->result = NULL;
  }
  show(1, 1);
  /* Those close by wait until fewer are on their way. */
  int visible = queued;
  assert(visible >= 6 && visible <= 9);
  assert(work_off());
  show(1, 1);
  assert(queued == 6);
  while (work_off()) {
    show(1, 1);
  }
  show(1, 1);
  assert(!queued && decoded == 15);
  pixel(20, 20, 0, 255, 0);
  pixel(100, 80, 0, 255, 0);
  int most = 0;
  for (int top = 0; top < 50 * 64; top += 40) {
    for (int i = 0; i < Count; i++) {
      app->image[i].y = i / 3 * 64 - top;
    }
    show(1, 1);
    while (work_off()) {
      show(1, 1);
    }
    pixel(20, 60, 0, 255 * ((60 + top) % 64 < 38), 0);
    most = (int)scene->texture_count > most ? (int)scene->texture_count : most;
  }
  assert(most <= 12 && decoded > 150 && decoded <= Count);
  int before = decoded;
  for (int i = 0; i < Count; i++) {
    app->image[i].y = i / 3 * 64;
  }
  show(1, 1);
  assert(queued && work_off());
  assert(decoded > before);
}

static int wake(void) {
  woken++;
  return 1;
}

/* Has a worker take the next picture and returns its color, or 0 without one. */
static int take(void) {
  unsigned char *bytes;
  size_t length;
  File file;
  int job = gpu_picture_next(&bytes, &length, NULL);
  if (!job) {
    return 0;
  }
  assert(length == sizeof file);
  memcpy(&file, bytes, sizeof file);
  gpu_picture_bytes_free(bytes, length);
  decode_wanted(job, &file);
  return file.color[0];
}

/* Cancel and requeue both forms of an image between two colliding IDs. */
static void pending_pictures(void) {
  restart(1 << 20);
  gpu_pictures_open(&(GpuPictureHost){.decode = start, .wake = wake});
  woken = 0;
  add(-1, &red, 0, 0, 24)->result = NULL;
  add(-257, &green, 32, 0, 24)->result = NULL;
  AppImage *mask = add(-257, &green, 64, 0, 24);
  mask->result = NULL;
  mask->tinted = 1;
  add(-513, &blue, 96, 0, 24)->result = NULL;
  show(1, 1);
  show(1, 1);
  assert(woken == 4);
  gpu_picture_gone(-257);
  assert(gpu_picture_known(-1) && !gpu_picture_known(-257) && gpu_picture_known(-513));
  show(1, 1);
  assert(woken == 6);
  assert(take() == 255);
  for (int i = 0; i < 3; i++) {
    take();
  }
  assert(decoded == 4 && gpu_pictures_collect());
  show(1, 1);
  assert(woken == 6);
  pixel(12, 12, 255, 0, 0);
  pixel(44, 12, 0, 255, 0);
  pixel(108, 12, 0, 0, 255);
  gpu_picture_gone(-257);
  assert(!gpu_picture_known(-257));
}

/* Finished jobs surround both a queued and a running job in one resource
 * bucket. Collecting them must leave both remaining links usable. */
static void partial_collection(void) {
  restart(0);
  for (int i = 0; i < 6; i++) {
    add(-1 - 256 * i, &red, 20 * i, 0, 16)->result = NULL;
  }
  show(1, 1);
  assert(queued == 6 && gpu_picture_wanted(queue[1].job));
  for (int i = 0; i < queued; i++) {
    if (i != 1 && i != 3) {
      decode(queue[i].job, &queue[i].file);
    }
  }
  assert(gpu_pictures_collect() && !gpu_pictures_collect());
  gpu_picture_gone(app->image[3].resource);
  assert(!gpu_picture_wanted(queue[3].job));
  app->image[3].bytes = NULL;
  show(1, 1);
  for (int i = 0; i < 6; i++) {
    pixel(20 * i + 8, 8, (i == 1 || i == 3) ? 0 : 255, 0, 0);
  }
  decode_wanted(queue[1].job, &queue[1].file);
  assert(gpu_pictures_collect() && decoded == 5);
  queued = 0;
  show(1, 1);
  pixel(28, 8, 255, 0, 0);
  assert(!queued && !gpu_pictures_collect());
}

/* Both neighbours scroll away while a worker has the middle job. Only the
 * running job can still deliver pixels. */
static void cancel_neighbours(void) {
  restart(0);
  add(-1, &red, 0, 0, 32);
  add(-2, &green, 40, 0, 32);
  add(-3, &blue, 80, 0, 32);
  show(1, 1);
  assert(queued == 3 && gpu_picture_wanted(queue[1].job));
  clear();
  show(1, 1);
  assert(!gpu_picture_known(-1) && gpu_picture_known(-2) && !gpu_picture_known(-3));
  assert(!gpu_picture_wanted(queue[0].job) && !gpu_picture_wanted(queue[2].job));
  decode_wanted(queue[1].job, &queue[1].file);
  queued = 0;
  add(-2, &green, 0, 0, 32);
  show(1, 1);
  assert(!queued && decoded == 1 && results[2] == 1);
  pixel(16, 16, 0, 255, 0);
}

/* All resources share a bucket. Leaving the scene and leaving the visible
 * range cancel different batches, without taking a prepared or running job. */
static void prune_batches(void) {
  restart(1 << 20);
  AppImage hint = *add(255, &red, 0, 0, 16);
  assert(gpu_picture_prepare(&hint));
  clear();
  for (int i = 0; i < 6; i++) {
    add(-1 - 256 * i, &green, 20 * i, 0, 16)->result = NULL;
  }
  show(1, 1);
  assert(queued == 7 && gpu_picture_wanted(queue[2].job));
  app->nimage = 4;
  app->npaint = 0;
  gpu_pictures_begin(app, 1, 1);
  for (int i = 0; i < 6; i++) {
    assert(gpu_picture_known(-1 - 256 * i) == (i < 4));
  }
  gpu_pictures_end(app);
  for (int i = 0; i < 6; i++) {
    assert(gpu_picture_known(-1 - 256 * i) == (i == 1));
  }
  assert(gpu_picture_known(255));
  decode_wanted(queue[2].job, &queue[2].file);
  assert(work_off() && decoded == 2);
}

/* Workers that take the next picture get the nearest one, whatever came first. */
static void nearest(void) {
  enum { Rows = 12 };

  static File files[Rows];
  restart(1 << 20);
  gpu_pictures_open(&(GpuPictureHost){.decode = start, .wake = wake, .idle = 1 << 20});
  woken = 0;
  AppImage hint = *add(1, &red, 0, 0, 32);
  clear();
  assert(gpu_picture_prepare(&hint) && woken == 1);
  for (int i = 0; i < Rows; i++) {
    files[i] = green;
    files[i].color[0] = (unsigned char)(i + 1);
    files[i].broken = i == Rows - 1;
    add(-1 - i, &files[i], 0, (i - 4) * 64 + 2, 56);
  }
  app->image[2].result = NULL;
  show(1, 1);
  assert(woken == 1 + Rows && !queued);
  /* The visible ones, for which a scene waits, and those close by. */
  assert(take() == 5 && take() == 6 && gpu_pictures_collect());
  assert(take() == 7 && take() == 4 && take() == 8 && !gpu_pictures_collect());
  for (int i = 0; i < Rows; i++) {
    app->image[i].y -= 5 * 64;
  }
  show(1, 1);
  /* What is visible now was far away. The third has gone past and nobody listens. */
  assert(take() == 10 && take() == 11 && gpu_pictures_collect());
  /* One scene tells of all that nobody sees, and of the broken one. */
  assert(take() == 12 && take() == 9 && take() == 2 && !gpu_pictures_collect());
  assert(!results[12] && take() == 1 && gpu_pictures_collect());
  show(1, 1);
  assert(results[12] == -1 && results[9] == 1 && results[1] == 1);
  /* An explicit page layer has priority over the speculative icon, while
   * both still wait for mounted content. */
  File layer = red;
  layer.color[0] = 77;
  AppImage page_hint = hint;
  page_hint.resource = 22;
  page_hint.bytes = (const unsigned char *)&layer;
  page_hint.mime = "image/webp";
  page_hint.paged = 1;
  assert(gpu_picture_prepare(&page_hint) && take() == 77);
  /* The original speculative icon comes last. */
  assert(take() == 255 && !take() && !gpu_pictures_collect() && !queued);
}

/* While contents glide, workers go by what the window shows by then: the program's
 * scene has the first two rows in sight, the window the sixth and seventh. */
static void gliding(void) {
  enum { Rows = 12 };

  static File files[Rows];
  restart(1 << 20);
  gpu_pictures_open(&(GpuPictureHost){.decode = start, .wake = wake, .idle = 1 << 20});
  for (int i = 0; i < Rows; i++) {
    files[i] = green;
    files[i].color[0] = (unsigned char)(i + 1);
    add(-1 - i, &files[i], 0, i * 64 + 2, 56)->result = NULL;
  }
  AppPose pose[3] = {{5000, {1, 0, 0, 1, 0, 0}, 1},
                     {5010, {1, 0, 0, 1, 0, -320}, 1},
                     {500000, {1, 0, 0, 1, 0, -640}, 1}};
  AppSlide slide = {.to = Rows, .port = {0, 0, 128, 128}, .count = 3, .pose = pose};
  AppAhead ahead = {.time = 5000, .slides = 1, .slide = &slide};
  app->ahead = &ahead;
  show(1, 1);
  static const int turns[Rows] = {7, 6, 8, 9, 10, 11, 12, 5, 4, 3, 2, 1};
  for (int i = 0; i < Rows; i++) {
    assert(take() == turns[i]);
    /* A new scene shows those in sight, wherever the program had them. */
    assert(gpu_pictures_collect() == (i < 2 || i > 9));
  }
  assert(!take());
  /* Where it comes to rest, only what is close by stays. */
  show(1, 1);
  clear();
  for (int i = 0; i < Rows; i++) {
    add(-1 - i, &files[i], 0, (i - 10) * 64 + 2, 56)->result = NULL;
  }
  show(1, 1);
  pixel(20, 30, 11, 255, 0);
  pixel(20, 90, 12, 255, 0);
  assert(!take());
}

/* Race collection against preparation in both orders. The renderer prepares
 * the leading tile first and the ordinary draw retries a failed one. */
static void prepare_glide_tiles(int collected) {
  restart(0);
  gpu_pictures_open(
      &(GpuPictureHost){.decode = start, .wake = wake, .prepare_tiles = 1});
  File first = {.w = 57, .h = 57, .color = {255, 0, 0, 255}};
  File second = {.w = 57, .h = 57, .color = {25, 255, 0, 255}};
  add(-1, &first, 0, 0, 56)->result = NULL;
  add(-2, &second, 0, 64, 56)->result = NULL;
  AppPose pose[] = {{100, {1, 0, 0, 1, 0, 0}, 1}, {500000, {1, 0, 0, 1, 0, -64}, 1}};
  AppSlide slide = {.to = 2, .port = {0, 0, 128, 128}, .count = 2, .pose = pose};
  AppAhead ahead = {.time = 100, .slides = 1, .slide = &slide};
  app->ahead = &ahead;
  show(1, 1);
  gpu_renderer_trim(renderer);
  assert(!gpu_picture_ready_tile());
  assert(take() == 25 && take() == 255 && !take());
  if (collected) {
    assert(gpu_pictures_collect());
    assert(!gpu_pictures_collect());
  }
  if (collected >= 2) {
    if (collected == 2) {
      gpu_pictures_trim(1, 0);
    } else {
      show(1, 1);
      pixel(20, 90, 25, 255, 0);
    }
    assert(!gpu_picture_ready_tile());
    return;
  }
  GpuImage *tile = gpu_picture_ready_tile();
  assert(tile && tile->pixels[0] == 25);
  assert(gpu_renderer_prepare_tile(renderer, tile));
  assert(!tile->pixels && !gpu_renderer_prepare_tile(renderer, tile));
  gpu_image_release(tile);
  tile = gpu_picture_ready_tile();
  assert(tile && tile->pixels[0] == 255 && !gpu_picture_ready_tile());
  fail_texture = textures + 1;
  assert(!gpu_renderer_prepare_tile(renderer, tile) && tile->pixels);
  fail_texture = 0;
  gpu_image_release(tile);
  assert(gpu_pictures_collect() == !collected);
  int before = textures;
  show(1, 1);
  assert(textures == before + 1 && decoded == 2);
  pixel(20, 20, 255, 0, 0);
  pixel(20, 90, 25, 255, 0);
}

/* A drag can bring a thumbnail back before the program catches up. The
 * replacement scene should keep those pixels on screen without a new decode. */
static void drag_back(void) {
  restart(1 << 20);
  File tile = {.w = 160, .h = 90, .color = {0, 255, 0, 255}};
  AppImage *image = add(-1, &tile, 0, 0, 64);
  show(1, 1);
  assert(work_off());
  show(1, 1);
  pixel(32, 32, 0, 255, 0);
  int uploaded = textures;

  AppPose pose = {100, {1, 0, 0, 1, 0, 0}, 1};
  AppSlide slide = {
      .to = 1,
      .port = {0, 0, 128, 128},
      .count = 1,
      .pose = &pose,
      .follow = {
          .gesture = 7, .down = 1, .density = 1, .offset = 384, .most = 512, .way = 1}};
  AppAhead ahead = {.time = 100, .slides = 1, .slide = &slide};
  app->ahead = &ahead;
  image->y = -384;
  show(1, 1);
  GpuHold hold = {.finger = {{.gesture = 7, .y = 384, .time = 110}}};
  assert(gpu_scene_move(scene, 110, &hold));
  assert(gpu_renderer_draw(renderer, scene, 0, 0) == 1);
  pixel(32, 32, 0, 255, 0);

  app->ahead = NULL;
  image->y = 0;
  show(1, 1);
  assert(!queued && decoded == 1 && textures == uploaded);
  pixel(32, 32, 0, 255, 0);

  /* Low memory still clears a distant thumbnail, even during a drag. */
  app->ahead = &ahead;
  image->y = -384;
  show(1, 1);
  gpu_pictures_trim(1, 0);
  app->ahead = NULL;
  image->y = 0;
  show(1, 1);
  assert(queued == 1 && work_off());
  show(1, 1);
  pixel(32, 32, 0, 255, 0);
}

/* Two lists reveal different rows at the same time. Ties between the new
 * rows use job order. The old rows are then ranked by their own slide. */
static void opposite_slides(void) {
  restart(1 << 20);
  gpu_pictures_open(&(GpuPictureHost){.decode = start, .wake = wake, .idle = 1 << 20});
  File files[4];
  const int y[] = {8, 136, 8, -120};
  for (int i = 0; i < 4; i++) {
    files[i] = green;
    files[i].color[0] = (unsigned char)(i + 1);
    add(-1 - i, &files[i], i / 2 * 64, y[i], 48)->result = NULL;
  }
  AppPose up[] = {{100, {1, 0, 0, 1, 0, 0}, 1}, {110, {1, 0, 0, 1, 0, -128}, 1}};
  AppPose down[] = {{100, {1, 0, 0, 1, 0, 0}, 1}, {110, {1, 0, 0, 1, 0, 128}, 1}};
  AppSlide slides[] = {
      {.to = 2, .port = {0, 0, 64, 128}, .count = 2, .pose = up},
      {.from = 2, .to = 4, .port = {64, 0, 64, 128}, .count = 2, .pose = down}};
  AppAhead ahead = {.time = 100, .slides = 2, .slide = slides};
  app->ahead = &ahead;
  show(1, 1);
  assert(take() == 2 && take() == 4 && gpu_pictures_collect());
  assert(take() == 3 && take() == 1 && gpu_pictures_collect());
  assert(!take());
  clear();
}

/* Photos of phones. Those in rounds, which decoders keep whole, wait for each other. */
static unsigned char photos[4][32];

static const unsigned char *photo(int id, int w, int h, int kind, int parts) {
  const unsigned char head[] = {
      0xff, 0xd8, 0xff, 0xe0, 0,    4,      1, 2, /* something else first */
      0xff, kind, 0,    11,   8,    h >> 8, h, w >> 8, w,
      3,    1,    1,    1,    0xff, 0xda,   0, 3,      parts};
  assert(sizeof head <= sizeof photos[id]);
  memcpy(photos[id], head, sizeof head);
  return photos[id];
}

static int next(void) {
  unsigned char *bytes;
  size_t length;
  int job = gpu_picture_next(&bytes, &length, NULL);
  if (job) {
    gpu_picture_bytes_free(bytes, length);
  }
  return job;
}

static void photographs(void) {
  enum { Plain = 0xc0, Rounds = 0xc2 };

  restart(1 << 20);
  gpu_pictures_open(&(GpuPictureHost){.decode = start, .wake = wake, .idle = 1 << 20});

  static const struct {
    int w, h, kind, parts;
  } kinds[4] = {{8160, 6120, Rounds, 1},
                {8160, 6120, Plain, 1}, /* its colors come one after the other */
                {16320, 12240, Plain, 3},
                {4000, 3000, Rounds, 1}};

  for (int i = 0; i < 4; i++) {
    AppImage *image = add(-1 - i, &red, 0, i * 32, 32);
    image->mime = "image/jpeg";
    image->bytes = photo(i, kinds[i].w, kinds[i].h, kinds[i].kind, kinds[i].parts);
    image->length = sizeof photos[i];
  }
  woken = 0;
  show(1, 1);
  int first = next(), plain = next(), small = next();
  assert(woken == 4 && first && plain && small && !next());
  unsigned char pixel[4] = {255, 0, 0, 255};
  const GpuPixels one = {pixel, 1, 1, 4, 0};
  /* 200 megapixels go down to a thumbnail; a header that claims more is refused. */
  assert(gpu_picture_reduce(plain, 16320, 12240) == 256);
  assert(gpu_picture_reduce(small, 65500, 65500) == 0);
  assert(gpu_picture_reduce(first, 8160, 6120) == 128);
  assert(gpu_picture_reduce(first, 16320, 12240) == 0);
  gpu_picture_done(plain, &one);
  gpu_picture_done(small, &one);
  gpu_pictures_collect();
  assert(woken == 5 && !next()); /* the second one waits for the first */
  gpu_picture_done(first, &one);
  gpu_pictures_collect();
  assert(woken == 6);
  int second = next();
  assert(second);
  gpu_picture_done(second, NULL);
  assert(!next() && gpu_pictures_collect());
}

static int program_loads(void *host, int id, const unsigned char **bytes,
                         size_t *length, const char **mime, int *edge) {
  (void)host, (void)id, (void)bytes, (void)length, (void)mime, (void)edge;
  return 0;
}

static void redraw(void) {
  assert(gpu_renderer_draw(renderer, scene, 0, 0) >= 0);
}

/* A picture that comes late appears bit by bit, without a new scene. */
static void appearing(void) {
  enum { FADE = 400 };

  restart(1 << 20);
  gpu_pictures_open(&(GpuPictureHost){.decode = start, .idle = 1 << 20, .fades = 1});
  add(-1, &red, 0, 0, 32)->fade = FADE;
  AppImage *next = add(-2, &blue, 0, 160, 32); /* close to the visible part */
  next->fade = FADE;
  static const AppAhead still = {0};
  app->ahead = &still;
  show(1, 1);
  assert(work_off());
  show(1, 1);
  double first = gpu_scene_time(scene);
  assert(first > 0 && gpu_scene_moves_until(scene, NULL) == first + FADE);
  pixel(16, 16, 0, 0, 0);
  assert(gpu_scene_move(scene, first + FADE / 2., NULL));
  redraw();
  pixel(16, 16, 128, 0, 0);
  /* The next scene goes on with it. The other one was there before its place was. */
  next->y = 64;
  usleep(20000);
  show(1, 1);
  assert(gpu_scene_time(scene) > first);
  assert(gpu_scene_moves_until(scene, NULL) == first + FADE);
  pixel(16, 80, 0, 0, 255);
  assert(gpu_scene_move(scene, first + FADE, NULL));
  redraw();
  pixel(16, 16, 255, 0, 0);
  assert(!gpu_scene_move(scene, first + FADE + 100, NULL));
  usleep(FADE * 1000);
  show(1, 1);
  assert(!gpu_scene_moves_until(scene, NULL));
  pixel(16, 16, 255, 0, 0);

  /* So does one whose bytes the program still loads. Its decoder is quick. */
  restart(1 << 20);
  gpu_pictures_open(
      &(GpuPictureHost){.decode = start, .idle = 1 << 20, .fades = 1, .spare = 1000});
  for (int loaded = 0; loaded < 2; loaded++) {
    clear();
    for (int i = 0; i < 2; i++) {
      AppImage *image = add(-3 - i, &red, 0, i ? 64 : 0, 32);
      image->fade = FADE;
      image->load = image->bytes ? program_loads : NULL;
      image->bytes = loaded || i ? image->bytes : NULL;
    }
    show(1, 1);
    pixel(16, 80, 255, 0, 0);
    pixel(16, 16, 0, 0, 0);
  }
  assert(gpu_scene_moves_until(scene, NULL) == gpu_scene_time(scene) + FADE);
}

/* A preview of a few hundred bytes is there with its scene, before all photos. */
static unsigned char previews[3][sizeof(File) + 24];

static AppImage *preview(int id, int w, int h, int y) {
  static const File file = {.w = 16, .h = 16, .color = {0, 255, 0, 255}};
  const unsigned char head[24] = {
      0x89, 'P', 'N', 'G', [18] = w >> 8, w, [22] = h >> 8, h};
  unsigned char *bytes = previews[id];
  memcpy(bytes, head, sizeof head);
  memcpy(bytes + sizeof head, &file, sizeof file);
  AppImage *image = add(-1 - id, &file, 0, y, 32);
  image->mime = "image/png";
  image->bytes = bytes;
  image->length = sizeof previews[id];
  return image;
}

static int decode_preview(int job, const AppImage *source, int now) {
  assert(now && source->length == sizeof previews[0]);
  File file;
  memcpy(&file, source->bytes + 24, sizeof file);
  decode(job, &file);
  return 1;
}

static void tiny_ones(void) {
  restart(1 << 20);
  gpu_pictures_open(
      &(GpuPictureHost){.decode = decode_preview, .wake = wake, .idle = 1 << 20});
  add(-10, &red, 0, 0, 32);
  preview(0, 16, 16, 0);
  preview(1, 16, 16, 160); /* close to the visible part */
  preview(2, 64, 64, 64);  /* too large for one */
  woken = 0;
  show(1, 1);
  assert(decoded == 2 && woken == 2);
  pixel(16, 16, 0, 255, 0);
  assert(next() && next() && !next());

  /* Where no scene can have a picture at once, it goes before a nearer photo. */
  restart(1 << 20);
  gpu_pictures_open(&(GpuPictureHost){
      .decode = decode_preview, .wake = wake, .idle = 1 << 20, .waits = 1});
  add(-10, &red, 0, 0, 32);
  preview(0, 16, 16, 160);
  show(1, 1);
  unsigned char *bytes;
  size_t length;
  assert(gpu_picture_next(&bytes, &length, NULL) && length == sizeof previews[0]);
  gpu_picture_bytes_free(bytes, length);
  assert(next() && !next());
}

/* Pages of a program: prepared, shown, left and back; the margin isn't kept. */
static AppImage *page(int id, const File *file) {
  AppImage *image = add(id, file, 0, 0, 128);
  image->mime = "image/webp";
  image->paged = 1;
  return image;
}

static void pages(void) {
  static const File art = {
      .w = 1024, .h = 1024, .color = {0, 0, 255, 255}, .left = 512, .right = 256};
  restart(1 << 20);
  gpu_pictures_open(&(GpuPictureHost){.decode = start, .wake = wake, .idle = 1 << 20});
  page(1, &red);
  show(2, 1);
  assert(decoded == 1);
  page(2, &green)->x = app->w;
  show(2, 1);
  assert(decoded == 1 && gpu_picture_known(2));
  app->image[1].x = 0;
  show(2, 1);
  assert(decoded == 1 && take() == 0 && gpu_pictures_collect());
  show(2, 1);
  pixel(40, 40, 0, 255, 0);
  /* Two of the shown size with their margins cut off. */
  restart(2 * 4 * 66 * 256 + 100);
  AppImage hint = *page(1, &art);
  clear();
  assert(!gpu_picture_known(1) && gpu_picture_prepare(&hint) && queued == 1);
  assert(gpu_picture_known(1) && !work_off() && decoded == 1 && reduced == 1);
  gpu_pictures_trim(0, 0);
  assert(!gpu_picture_known(1));
  assert(gpu_picture_prepare(&hint));
  /* A visible page doesn't wait for its turn. */
  page(1, &art);
  show(2, 1);
  assert(decoded == 2 && reduced == 4);
  pixel(30, 50, 0, 0, 0);
  pixel(80, 50, 0, 0, 255);
  pixel(110, 50, 0, 0, 0);
  assert(!work_off() && decoded == 2);
  int before = textures;
  for (int round = 0; round < 2; round++) {
    clear();
    page(2, &art);
    show(2, 1);
    clear();
    page(1, &art);
    show(2, 1);
  }
  assert(decoded <= 3 && textures <= before + 1);
  for (int id = 3; id < 6; id++) {
    clear();
    page(id, &art);
    show(2, 1);
  }
  assert(!gpu_picture_known(1) && gpu_picture_known(3) && gpu_picture_known(4));
  assert(gpu_pictures_trim(1, 0));
  assert(!gpu_picture_known(3) && !gpu_picture_known(4) && gpu_picture_known(5));
  /* The next page is prepared as a whole and takes nothing from this one. */
  App *now = app;
  app = calloc(1, sizeof *app);
  assert(app);
  clear();
  page(7, &art);
  add(-6, &red, 0, 0, 10);
  show(2, 0);
  assert(queued == 1 && !work_off());
  free(app);
  app = now;
  before = decoded;
  show(2, 1);
  assert(gpu_picture_known(7) && gpu_picture_known(5) && decoded == before);
  clear();
  page(7, &art);
  show(2, 1);
  pixel(80, 50, 0, 0, 255);
  assert(decoded == before);
}

/* A carousel: on to the adjacent page and back, twice, what is there serves both
 * ways, without decoding again or another texture. */
static void carousel(void) {
  static const File shots[3] = {{.w = 600, .h = 600, .color = {255, 0, 0, 255}},
                                {.w = 600, .h = 600, .color = {0, 255, 0, 255}},
                                {.w = 600, .h = 600, .color = {0, 0, 255, 255}}};
  restart(1 << 20);
  gpu_pictures_open(&(GpuPictureHost){.decode = start, .wake = wake, .idle = 1 << 20});
  int before = textures;
  for (int i = 0; i < 3; i++) {
    clear();
    page(i + 1, &shots[i]);
    show(2, 1);
    take(); /* the first scene has its page at once, the others a worker has */
    show(2, 1);
    assert(decoded == i + 1); /* each page decodes once, by the time it shows */
    pixel(40, 40, shots[i].color[0], shots[i].color[1], shots[i].color[2]);
  }
  int uploads = textures;
  assert(uploads == before + 3);
  assert(gpu_picture_known(1) && gpu_picture_known(2) && gpu_picture_known(3));
  for (int round = 0; round < 2; round++) {
    clear();
    page(2, &shots[1]);
    show(2, 1);
    assert(!queued);
    pixel(40, 40, 0, 255, 0);
    clear();
    page(1, &shots[0]);
    show(2, 1);
    assert(!queued);
    pixel(40, 40, 255, 0, 0);
  }
  assert(decoded == 3 && textures == uploads);
  assert(gpu_picture_known(1) && gpu_picture_known(2) && gpu_picture_known(3));
}

/* Small pictures that were prepared, used with and without a tint. */
static void icons(void) {
  static const File icon = {
      .w = 32, .h = 32, .color = {255, 255, 255, 255}, .right = 16};
  restart(1 << 20);
  AppImage hint = *add(1, &icon, 0, 0, 32);
  clear();
  assert(gpu_picture_prepare(&hint) && !work_off());
  AppImage *shown = add(1, &icon, 0, 0, 32);
  shown->tinted = 1;
  shown->tint = 0xff8000;
  show(2, 1);
  assert(decoded == 1);
  pixel(5, 5, 255, 128, 0);
  pixel(25, 5, 0, 0, 0);
  /* Once more, while a worker has yet to start. */
  hint = *add(2, &icon, 40, 0, 32);
  app->nimage = app->npaint = 1;
  assert(gpu_picture_prepare(&hint));
  shown = add(2, &icon, 40, 0, 32);
  shown->tinted = 1;
  shown->tint = 0x00ff00;
  add(2, &icon, 80, 0, 32);
  show(2, 1);
  pixel(45, 5, 0, 255, 0);
  pixel(85, 5, 255, 255, 255);
  assert(decoded == 3 && !work_off());
  gpu_pictures_trim(1, 1);
  int before = textures;
  show(2, 1);
  assert(decoded == 3 && textures == before);
}

/* A canvas brings its pixels, and a new picture for each of its frames. */
static void fragment_canvas(void) {
  restart(1 << 20);
  const char code[] = "vec4 shade(vec2 uv, vec2 extent){return vec4(step(.5,uv.x),"
                      "extent.x/120.,data[0].z,1.);}";
  unsigned char frame[12 + sizeof(GpuFragment) + sizeof code] = {1, 0, 0, 0, 1};
  memcpy(frame + 12 + sizeof(GpuFragment), code, sizeof code);
  for (int id = 1; id <= 2; id++) {
    float blue = id - 1;
    memcpy(frame + 12 + 2 * sizeof(float), &blue, sizeof blue);
    clear();
    AppImage *image = add(-id, &red, 0, 0, 40);
    image->w = 120;
    image->bytes = frame;
    image->length = sizeof frame;
    image->mime = "image/x-ziran-fragment";
    show(1, 1);
    pixel(0, 20, 0, 255, 255 * (id - 1));
    pixel(119, 20, 255, 255, 255 * (id - 1));
    pixel(60, 42, 0, 0, 0);
  }
}

static void canvas(void) {
  restart(1 << 20);
  unsigned char frame[8 + 8 * 8 * 4] = {8, 0, 0, 0, 8, 0, 0, 0};
  int before = textures;
  for (int id = 1; id < 6; id++) {
    for (int i = 0; i < 64; i++) {
      memcpy(frame + 8 + i * 4,
             (unsigned char[]){(unsigned char)(id * 40), 0, 200, 128}, 4);
    }
    clear();
    AppImage *image = add(-id, &red, 0, 0, 40);
    image->bytes = frame;
    image->length = sizeof frame;
    image->mime = "image/x-ziran-rgba";
    show(1, 1);
    assert(results[id] == 1);
    pixel(20, 20, id * 20, 0, 100);
    assert(scene->textures[0].image && !scene->textures[0].image->pixels);
  }
  assert(!decoded && !queued && textures == before + 5);
  assert(!gpu_picture_known(-4) && gpu_picture_known(-5));
}

/* What the window doesn't show goes when memory is short, and only that. */
static void scarce(void) {
  restart(1 << 20);
  add(-1, &red, 0, 0, 60);
  add(-2, &green, 0, 140, 60);
  add(3, &blue, 64, 0, 60);
  show(1, 1);
  assert(work_off());
  show(1, 1);
  int before = textures, work = decoded;
  assert(before && work == 3);
  gpu_pictures_trim(1, 0);
  show(1, 1);
  assert(textures == before && queued == 1); /* the one below the window */
  work_off();
  pixel(30, 30, 255, 0, 0);
  pixel(90, 30, 0, 0, 255);
  /* The program lets go of one that is still in the scene. */
  gpu_picture_gone(-1);
  assert(!gpu_picture_known(-1));
}

static EGLDisplay display;
static EGLConfig config;
static EGLSurface surface;
static EGLContext context;

static void open_context(void) {
  EGLint attributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  context = eglCreateContext(display, config, EGL_NO_CONTEXT, attributes);
  assert(eglMakeCurrent(display, surface, surface, context));
  char error[128];
  renderer = gpu_renderer_create(NULL, error, sizeof error);
  assert(renderer);
  gpu_renderer_viewport(renderer, 256, 256);
}

static void close_context(void) {
  gpu_renderer_destroy(renderer);
  eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroyContext(display, context);
}

/* The graphics context goes with the textures. The next scene has all it showed. */
static void lost(void) {
  restart(1 << 20);
  add(-1, &red, 0, 0, 60);
  add(2, &blue, 64, 0, 60);
  add(-3, &green, 0, 64, 60);
  show(1, 1);
  assert(work_off());
  show(1, 1);
  int before = decoded;
  close_context();
  open_context();
  assert(!gpu_scene_usable(scene));
  show(1, 1);
  assert(decoded == before + 3 && !queued && gpu_scene_usable(scene));
  pixel(30, 30, 255, 0, 0);
  pixel(90, 30, 0, 0, 255);
  pixel(30, 90, 0, 255, 0);
}

static int rounds;

static void *worker(void *unused) {
  (void)unused;
  for (;;) {
    int job = __atomic_exchange_n(&rounds, 0, __ATOMIC_ACQ_REL);
    if (job < 0) {
      return NULL;
    }
    if (job) {
      decode(job, &blue);
    }
  }
}

static int start_elsewhere(int job, const AppImage *source, int now) {
  (void)source;
  if (now) {
    decode(job, &blue);
  } else {
    while (__atomic_load_n(&rounds, __ATOMIC_ACQUIRE)) {
    }
    __atomic_store_n(&rounds, job, __ATOMIC_RELEASE);
  }
  return 1;
}

/* A page becomes visible while a worker may or may not have started on it. */
static void threads(void) {
  pthread_t thread;
  restart(0);
  gpu_pictures_open(&(GpuPictureHost){.decode = start_elsewhere, .idle = 0});
  assert(!pthread_create(&thread, NULL, worker, NULL));
  for (int i = 1; i < 300; i++) {
    clear();
    AppImage hint = *page(i, &blue);
    clear();
    assert(gpu_picture_prepare(&hint));
    if (i % 3 == 0) {
      usleep((unsigned)(i % 7) * 100);
    }
    page(i, &blue);
    show(2, 1);
    pixel(100, 100, 0, 0, 255);
  }
  while (__atomic_load_n(&rounds, __ATOMIC_ACQUIRE)) {
  }
  __atomic_store_n(&rounds, -1, __ATOMIC_RELEASE);
  assert(!pthread_join(thread, NULL));
}

/* A host that never has a picture at once, like a browser. */
static void waits(void) {
  restart(1 << 20);
  hands_over = 1;
  gpu_pictures_open(&(GpuPictureHost){.decode = start, .idle = 1 << 20, .waits = 1});
  add(1, &red, 0, 0, 50);
  add(2, &green, 60, 0, 50)->tinted = 1;
  app->image[1].tint = 0x0000ff;
  add(3, &blue, 0, 60, 50);
  show(2, 1);
  assert(!decoded && queued == 3);
  pixel(25, 25, 0, 0, 0);
  assert(work_off() && decoded == 3);
  show(2, 1);
  pixel(25, 25, 255, 0, 0);
  pixel(85, 25, 0, 0, 255);
  pixel(25, 85, 0, 0, 255);
  close_context();
  open_context();
  show(2, 1);
  assert(queued == 3 && work_off() && decoded == 6);
  show(2, 1);
  pixel(25, 25, 255, 0, 0);
  pixel(85, 25, 0, 0, 255);
  hands_over = 0;
}

int main(void) {
  display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  assert(eglInitialize(display, NULL, NULL) && eglBindAPI(EGL_OPENGL_ES_API));
  EGLint wanted[] = {EGL_SURFACE_TYPE,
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
  EGLint size[] = {EGL_WIDTH, 256, EGL_HEIGHT, 256, EGL_NONE}, count;
  assert(eglChooseConfig(display, wanted, &config, 1, &count) && count);
  surface = eglCreatePbufferSurface(display, config, size);
  open_context();
  app = calloc(1, sizeof *app);
  assert(app);
  retry_batch();
  retry_reveal();
  prepare_reveal(1);
  prepare_reveal(-1);
  recycling();
  moving_recycling();
  oldest_storage_first();
  sizes();
  placement();
  failures();
  far();
  pending_pictures();
  partial_collection();
  cancel_neighbours();
  prune_batches();
  nearest();
  gliding();
  prepare_glide_tiles(0);
  prepare_glide_tiles(1);
  prepare_glide_tiles(2);
  prepare_glide_tiles(3);
  drag_back();
  opposite_slides();
  photographs();
  tiny_ones();
  appearing();
  pages();
  carousel();
  icons();
  canvas();
  fragment_canvas();
  scarce();
  lost();
  waits();
  threads();
  gpu_scene_destroy(scene);
  gpu_pictures_close();
  close_context();
  free(app);
  puts("gpu_pictures_test: passed recycling, sizes, failures, far, nearest and gliding "
       "pictures, "
       "photos of "
       "phones, pages, a carousel that returns, icons, canvas frames, low memory, a "
       "lost context, a host that waits and a worker that is late");
  return 0;
}
