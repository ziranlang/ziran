#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "gpu_view.h"
#include "gpu_capture.h"
#include "../../runtime/threading.h"
#include "../gpu/pace.h"
#include "../../ui/damage.h"
#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

struct X11GpuView {
  ZxExecutor *executor;
  const GpuCapture *capture;
  GpuRenderHost host;
  void (*render_close)(void);
  UiDamage damage;
  char *display;
  Window window;
  X11Gpu *context;
  GpuRenderer *renderer;
  GpuScene *scene;
  GpuPace pace;
  int moving; /* the last scene had moving views */
  char failure[256];
  pthread_mutex_t lock;
  GpuScene *pending, **discard;
  GpuScene *warm;
  int warm_queued;
  size_t discards, discard_capacity;
  GpuHold hold;
  int queued, force, failed, timing;
  char error[256];
};

enum { EXIT_SECONDS = 2 };

/* Held during every task of the render thread. An exiting process takes it for
 * good, because exit() unloads the driver that the task still uses. */
static pthread_mutex_t rendering = PTHREAD_ERRORCHECK_MUTEX_INITIALIZER_NP;

static uint64_t timing_now(void) {
  struct timespec time;
  if (clock_gettime(CLOCK_MONOTONIC, &time)) {
    return 0;
  }
  return (uint64_t)time.tv_sec * UINT64_C(1000000000) + (uint64_t)time.tv_nsec;
}

static void take_discards(X11GpuView *view, GpuScene ***scenes, size_t *count) {
  *scenes = view->discard;
  *count = view->discards;
  view->discard = NULL;
  view->discards = view->discard_capacity = 0;
}

static void destroy_scenes(GpuScene **scenes, size_t count) {
  for (size_t i = 0; i < count; i++) {
    gpu_scene_destroy(scenes[i]);
  }
  free(scenes);
}

static int buffer_age(void *user) {
  X11GpuView *view = user;
  return x11_gpu_buffer_age(view->context);
}

static void open_view(X11GpuView *view) {
  view->context =
      x11_gpu_open(view->display, view->window, view->failure, sizeof view->failure);
  if (!view->context) {
    return;
  }
  view->host.user = view;
  view->host.buffer_age = buffer_age;
  view->renderer =
      gpu_renderer_create(&view->host, view->failure, sizeof view->failure);
  if (!view->renderer) {
    x11_gpu_close(view->context);
    view->context = NULL;
  }
}

static void open_render(void *payload) {
  pthread_mutex_lock(&rendering);
  open_view(payload);
  pthread_mutex_unlock(&rendering);
}

static void late_render(void *payload);

static void render(X11GpuView *view, int late) {
  uint64_t started = view->timing ? timing_now() : 0;
  GpuScene **discard;
  size_t discards;
  pthread_mutex_lock(&view->lock);
  GpuScene *next = view->pending;
  int force = view->force, failed = view->failed;
  GpuHold hold = view->hold;
  view->pending = NULL;
  view->force = view->queued = 0;
  take_discards(view, &discard, &discards);
  pthread_mutex_unlock(&view->lock);
  char error[256] = "";
  int result = 0;
  if (failed) {
    gpu_scene_destroy(next);
    destroy_scenes(discard, discards);
    return;
  }
  if (!view->renderer) {
    result = -1;
    snprintf(error, sizeof error, "%s",
             view->failure[0] ? view->failure : "GPU renderer is unavailable");
    gpu_scene_destroy(next);
  } else {
    GpuScene *scene = next ? next : view->scene;
    int show = 1;
    if (next) {
      show = gpu_pace_scene(&view->pace, next, &hold) || force;
    } else if (late) {
      show = gpu_pace_due(&view->pace, scene, zx_executor_clock(), &hold);
    }
    if (scene && show) {
      int width, height;
      gpu_scene_output(scene, &width, &height);
      if (x11_gpu_size(view->context, width, height, error, sizeof error)) {
        result = gpu_renderer_draw(view->renderer, scene, 0, force);
      } else {
        result = -1;
      }
    }
    if (result < 0) {
      if (!error[0]) {
        snprintf(error, sizeof error, "%s", gpu_renderer_error(view->renderer));
      }
      gpu_renderer_forget(view->renderer);
    }
    int damage[4];
    if (result > 0 &&
        !x11_gpu_present_region(
            view->context, gpu_renderer_damage(view->renderer, damage) ? damage : NULL,
            error, sizeof error)) {
      result = -1;
    }
  }
  /* Submit the visible frame before releasing old tiles. Drop discarded
   * references before sweeping so they don't linger until another draw. */
  destroy_scenes(discard, discards);
  if (view->renderer) {
    if (next) {
      gpu_scene_destroy(view->scene);
      view->scene = next;
      gpu_renderer_sweep(view->renderer);
    }
    zx_executor_alarm(view->executor, gpu_pace_next(&view->pace, view->scene, &hold),
                      late_render, view);
  }
  if (result < 0) {
    pthread_mutex_lock(&view->lock);
    view->failed = 1;
    snprintf(view->error, sizeof view->error, "%s", error);
    pthread_mutex_unlock(&view->lock);
  }
  if (view->timing && result) {
    uint64_t completed = timing_now();
    fprintf(stderr, "ZX_FRAME\t%" PRIu64 "\t%" PRIu64 "\t%d\n", started, completed,
            result);
  }
}

static void draw_render(void *payload) {
  pthread_mutex_lock(&rendering);
  render(payload, 0);
  pthread_mutex_unlock(&rendering);
}

static void warm_render(void *payload) {
  pthread_mutex_lock(&rendering);
  X11GpuView *view = payload;
  uint64_t started = view->timing ? timing_now() : 0;
  pthread_mutex_lock(&view->lock);
  GpuScene *scene = view->warm;
  view->warm = NULL;
  view->warm_queued = 0;
  pthread_mutex_unlock(&view->lock);
  int result = -1;
  if (!scene) {
    pthread_mutex_unlock(&rendering);
    return;
  }
  if (view->renderer) {
    result = gpu_renderer_warm(view->renderer, scene);
    if (result < 0) {
      gpu_renderer_forget(view->renderer);
    }
    gpu_renderer_sweep(view->renderer);
  }
  gpu_scene_destroy(scene);
  if (view->timing && started) {
    fprintf(stderr, "ZX_WARM_VIEW\t%" PRIu64 "\t%" PRIu64 "\t%d\n", started,
            timing_now(), result);
  }
  pthread_mutex_unlock(&rendering);
}

static void late_render(void *payload) {
  pthread_mutex_lock(&rendering);
  render(payload, 1);
  pthread_mutex_unlock(&rendering);
}

static void close_view(X11GpuView *view) {
  GpuScene **discard;
  size_t discards;
  pthread_mutex_lock(&view->lock);
  GpuScene *pending = view->pending;
  view->pending = NULL;
  GpuScene *warm = view->warm;
  view->warm = NULL;
  take_discards(view, &discard, &discards);
  pthread_mutex_unlock(&view->lock);
  /* The next frame's alarm would draw the scene and renderer freed here. */
  zx_executor_alarm(view->executor, 0, NULL, NULL);
  if (view->renderer && view->render_close) {
    view->render_close();
  }
  gpu_renderer_destroy(view->renderer);
  gpu_scene_destroy(view->scene);
  gpu_scene_destroy(pending);
  gpu_scene_destroy(warm);
  destroy_scenes(discard, discards);
  x11_gpu_close(view->context);
}

static void close_render(void *payload) {
  pthread_mutex_lock(&rendering);
  close_view(payload);
  pthread_mutex_unlock(&rendering);
}

static int queue_draw(X11GpuView *view) {
  if (view->queued) {
    return 0;
  }
  if (zx_executor_submit(view->executor,
                         (ZxTask){.run = draw_render, .payload = view})) {
    return -1;
  }
  view->queued = 1;
  return 0;
}

static void copy_error(char *error, size_t capacity, const char *message) {
  if (error && capacity) {
    snprintf(error, capacity, "%s", message);
  }
}

X11GpuView *x11_gpu_view_open(const char *display, Window window,
                              const GpuCapture *capture, const GpuRenderHost *host,
                              void (*render_close)(void), char *error,
                              size_t capacity) {
  X11GpuView *view = calloc(1, sizeof *view);
  if (!view) {
    copy_error(error, capacity, "cannot allocate GPU view");
    return NULL;
  }
  view->capture = capture;
  view->damage.picture = capture->picture;
  if (host) {
    view->host = *host;
  }
  view->render_close = render_close;
  view->window = window;
  const char *timing = getenv("ZIRAN_FRAME_TIMING");
  view->timing = timing && !strcmp(timing, "1");
  pthread_mutex_init(&view->lock, NULL);
  view->pace.interval = 1000.0 / 60;
  view->display = strdup(display);
  if (!view->display) {
    copy_error(error, capacity, "cannot allocate GPU view");
    free(view);
    return NULL;
  }
  ZxExecutorConfig config = {.workers = 1, .capacity = 2, .name = "zx-render"};
  view->executor = zx_executor_create(&config);
  if (!view->executor) {
    copy_error(error, capacity, "cannot create GPU render thread");
    pthread_mutex_destroy(&view->lock);
    free(view->display);
    free(view);
    return NULL;
  }
  if (zx_executor_submit(view->executor,
                         (ZxTask){.run = open_render, .payload = view})) {
    copy_error(error, capacity, "GPU initialization dispatch failed");
    zx_executor_destroy(view->executor);
    pthread_mutex_destroy(&view->lock);
    free(view->display);
    free(view);
    return NULL;
  }
  return view;
}

int x11_gpu_view_draw(X11GpuView *view, const App *app, int exposed, char *error,
                      size_t capacity) {
  if (!view || !app) {
    copy_error(error, capacity, "invalid GPU view or app");
    return -1;
  }
  pthread_mutex_lock(&view->lock);
  int failed = view->failed;
  if (failed) {
    copy_error(error, capacity, view->error);
  }
  pthread_mutex_unlock(&view->lock);
  if (failed) {
    return -1;
  }
  AppClip damage;
  int changed = ui_damage_update(&view->damage, app, &damage);
  /* Moving views may have left the places of the last scene. */
  int moving = app_ahead_moves(app->ahead);
  changed |= moving || view->moving;
  if (!changed && !exposed) {
    return 0;
  }
  view->moving = moving;
  GpuScene *next = NULL;
  if (changed) {
    next = x11_gpu_capture_scene(app, view->capture, error, capacity);
    if (!next) {
      view->damage.valid = 0;
      return -1;
    }
  }
  pthread_mutex_lock(&view->lock);
  int stored = 1;
  if (next && view->pending) {
    if (view->discards == view->discard_capacity) {
      size_t grown = view->discard_capacity ? view->discard_capacity * 2 : 4;
      GpuScene **list = realloc(view->discard, grown * sizeof *list);
      if (list) {
        view->discard = list;
        view->discard_capacity = grown;
      }
    }
    stored = view->discards < view->discard_capacity;
    if (stored) {
      view->discard[view->discards++] = view->pending;
    }
  }
  if (stored && next) {
    view->pending = next;
    view->hold.owners = 0;
  }
  view->force |= exposed;
  int queued = stored ? queue_draw(view) : -1;
  pthread_mutex_unlock(&view->lock);
  if (!stored) {
    gpu_scene_destroy(next);
    view->damage.valid = 0;
    copy_error(error, capacity, "out of memory for GPU scenes");
    return -1;
  }
  if (queued < 0) {
    view->damage.valid = 0;
    copy_error(error, capacity, "GPU submission dispatch failed");
    return -1;
  }
  return 1;
}

int x11_gpu_view_warm(X11GpuView *view, const App *app, char *error, size_t capacity) {
  if (!view || !app) {
    copy_error(error, capacity, "invalid GPU view or app");
    return -1;
  }
  GpuScene *scene = x11_gpu_capture_scene(app, view->capture, error, capacity);
  if (!scene) {
    return -1;
  }
  pthread_mutex_lock(&view->lock);
  /* A queued warm job takes whatever scene is newest when it runs. */
  GpuScene *old = view->warm;
  view->warm = scene;
  int queued = view->warm_queued;
  view->warm_queued = 1;
  pthread_mutex_unlock(&view->lock);
  if (queued) {
    gpu_scene_destroy(old);
    return 0;
  }
  if (zx_executor_submit(view->executor,
                         (ZxTask){.run = warm_render, .payload = view})) {
    pthread_mutex_lock(&view->lock);
    view->warm = NULL;
    view->warm_queued = 0;
    pthread_mutex_unlock(&view->lock);
    gpu_scene_destroy(scene);
    copy_error(error, capacity, "GPU warm submission dispatch failed");
    return -1;
  }
  return 0;
}

double x11_gpu_view_hold(X11GpuView *view, int owner) {
  pthread_mutex_lock(&view->lock);
  double time = zx_executor_clock();
  gpu_hold_add(&view->hold, owner, time);
  pthread_mutex_unlock(&view->lock);
  return time;
}

void x11_gpu_view_present(X11GpuView *view) {
  pthread_mutex_lock(&view->lock);
  view->force = 1;
  queue_draw(view);
  pthread_mutex_unlock(&view->lock);
}

void x11_gpu_view_invalidate(X11GpuView *view) {
  if (view) {
    view->damage.valid = 0;
  }
}

void x11_gpu_view_close(X11GpuView *view) {
  if (!view) {
    return;
  }
  zx_executor_call(view->executor, close_render, view);
  zx_executor_destroy(view->executor);
  pthread_mutex_destroy(&view->lock);
  ui_damage_dispose(&view->damage);
  free(view->display);
  free(view);
}

void x11_gpu_exit(void) {
  struct timespec limit;
  clock_gettime(CLOCK_REALTIME, &limit);
  limit.tv_sec += EXIT_SECONDS;
  if (pthread_mutex_timedlock(&rendering, &limit) == ETIMEDOUT) {
    /* The driver never returned. Exit handlers may save data first, but
     * unloading the driver may hang. */
    signal(SIGALRM, SIG_DFL);
    alarm(EXIT_SECONDS);
  }
  exit(1);
}
