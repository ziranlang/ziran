/* A view that still moves has an alarm for its next frame. Closing the view must
 * remove it: the render thread outlives the scene and the renderer by a moment. */
#include "../../src/platform/x11/gpu_view.h"
#include "../../src/platform/x11/gpu_capture.h"
#include "../../src/platform/gpu/pace.h"
#include "../../src/runtime/threading.h"
#include "../../src/ui/damage.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { FRAME = 20, SETTLE = 5 * FRAME };

struct GpuScene {
  int moves;
};

struct GpuRenderer {
  int unused;
};

struct X11Gpu {
  int unused;
};

static int frames, late, closed, after_close, scenes;

static void pass(int milliseconds) {
  struct timespec time = {0, milliseconds * 1000000L};
  nanosleep(&time, NULL);
}

static int count(int *value) {
  return __atomic_load_n(value, __ATOMIC_ACQUIRE);
}

static void add(int *value, int n) {
  __atomic_add_fetch(value, n, __ATOMIC_ACQ_REL);
}

double gpu_pace_next(const GpuPace *pace, const GpuScene *scene, const GpuHold *hold) {
  (void)pace;
  (void)hold;
  return scene ? zx_executor_clock() + FRAME : 0;
}

int gpu_pace_scene(GpuPace *pace, GpuScene *scene, const GpuHold *hold) {
  (void)pace;
  (void)scene;
  (void)hold;
  return 1;
}

int gpu_pace_due(GpuPace *pace, GpuScene *scene, double now, const GpuHold *hold) {
  (void)pace;
  (void)now;
  (void)hold;
  if (count(&closed)) {
    add(&after_close, 1); /* SCENE is freed */
    return 0;
  }
  add(&late, 1);
  return scene->moves;
}

/* The render thread is idle here. An alarm left behind comes due before the
 * executor learns that it has to end. */
int __real_zx_executor_destroy(ZxExecutor *);

int __wrap_zx_executor_destroy(ZxExecutor *executor) {
  pass(SETTLE);
  return __real_zx_executor_destroy(executor);
}

X11Gpu *x11_gpu_open(const char *display, Window window, char *error, unsigned size) {
  (void)display;
  (void)window;
  (void)error;
  (void)size;
  return calloc(1, sizeof(X11Gpu));
}

int x11_gpu_size(X11Gpu *gpu, int width, int height, char *error, unsigned size) {
  (void)gpu;
  (void)width;
  (void)height;
  (void)error;
  (void)size;
  return 1;
}

int x11_gpu_present_region(X11Gpu *gpu, const int *rect, char *error, unsigned size) {
  (void)gpu;
  (void)rect;
  (void)error;
  (void)size;
  return 1;
}

int x11_gpu_buffer_age(X11Gpu *gpu) {
  (void)gpu;
  return 0;
}

void x11_gpu_close(X11Gpu *gpu) {
  free(gpu);
  add(&closed, 1);
}

GpuRenderer *gpu_renderer_create(const GpuRenderHost *host, char *error, size_t size) {
  (void)host;
  (void)error;
  (void)size;
  return calloc(1, sizeof(GpuRenderer));
}

int gpu_renderer_draw(GpuRenderer *renderer, const GpuScene *scene, unsigned target,
                      int force) {
  (void)renderer;
  (void)scene;
  (void)target;
  (void)force;
  add(&frames, 1);
  return 1;
}

int gpu_renderer_warm(GpuRenderer *renderer, const GpuScene *scene) {
  (void)renderer;
  (void)scene;
  return 0;
}

void gpu_renderer_forget(GpuRenderer *renderer) {
  (void)renderer;
}

void gpu_renderer_sweep(GpuRenderer *renderer) {
  (void)renderer;
}

const char *gpu_renderer_error(const GpuRenderer *renderer) {
  (void)renderer;
  return "";
}

int gpu_renderer_damage(const GpuRenderer *renderer, int rect[4]) {
  (void)renderer;
  (void)rect;
  return 0;
}

void gpu_renderer_destroy(GpuRenderer *renderer) {
  free(renderer);
}

GpuScene *x11_gpu_capture_scene(const App *app, const GpuCapture *capture, char *error,
                                size_t size) {
  (void)app;
  (void)capture;
  (void)error;
  (void)size;
  GpuScene *scene = calloc(1, sizeof *scene);
  assert(scene);
  scene->moves = 1;
  add(&scenes, 1);
  return scene;
}

void gpu_scene_output(const GpuScene *scene, int *width, int *height) {
  (void)scene;
  *width = *height = 1;
}

void gpu_scene_destroy(GpuScene *scene) {
  if (scene) {
    free(scene);
    add(&scenes, -1);
  }
}

void gpu_hold_add(GpuHold *hold, int owner, double time) {
  (void)hold;
  (void)owner;
  (void)time;
}

int ui_damage_update(UiDamage *damage, const App *app, AppClip *out) {
  (void)damage;
  (void)app;
  (void)out;
  return 1;
}

void ui_damage_dispose(UiDamage *damage) {
  (void)damage;
}

/* Closing takes longer than a frame, as freeing a real context can. */
static void slow_close(void) {
  pass(2 * FRAME);
}

int main(void) {
  static App app;
  const GpuCapture capture = {0};
  char error[256] = "";
  X11GpuView *view =
      x11_gpu_view_open("", 0, &capture, NULL, slow_close, error, sizeof error);
  assert(view);
  assert(x11_gpu_view_draw(view, &app, 0, error, sizeof error) == 1);
  /* The view moves by itself, so an alarm is set when it closes. */
  for (int i = 0; i < 500 && count(&late) < 2; i++) {
    pass(FRAME / 4);
  }
  assert(count(&late) >= 2 && count(&frames) >= 2);
  x11_gpu_view_close(view);
  assert(closed == 1 && !scenes);
  if (after_close) {
    fprintf(stderr, "%d frames were drawn from a closed GPU view\n", after_close);
    return 1;
  }
  puts("GPU view: closing it while it moves leaves no frame behind");
  return 0;
}
