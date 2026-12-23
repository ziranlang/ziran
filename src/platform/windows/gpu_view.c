#include "gpu_view.h"
#include "../../runtime/threading.h"
#include "../gpu/pace.h"
#include "../gpu/raster.h"
#include "../../ui/damage.h"
#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct WindowsGpuView {
  ZxExecutor *executor;
  const GpuCapture *capture; /* the host keeps it current as the window moves */
  GpuRenderHost host;
  void (*render_close)(void);
  UiDamage damage;
  HWND window;
  WindowsGpu *context;
  GpuRenderer *renderer;
  int cpu;           /* raster.c draws, and GDI shows its frame */
  GpuRaster *raster; /* instead of CONTEXT and RENDERER */
  GpuScene *scene;
  GpuPace pace;
  int moving; /* the last scene had moving views */
  char failure[256];
  pthread_mutex_t lock;
  GpuScene *pending, **discard;
  size_t discards, discard_capacity;
  GpuHold hold;
  int queued, force, failed, timing;
  char error[256];
};

/* Nanoseconds, for ZIRAN_FRAME_TIMING=1: lines as the X11 view prints them. */
static uint64_t timing_now(void) {
  LARGE_INTEGER count, frequency;
  QueryPerformanceCounter(&count);
  QueryPerformanceFrequency(&frequency);
  return (uint64_t)(count.QuadPart / frequency.QuadPart * 1000000000 +
                    count.QuadPart % frequency.QuadPart * 1000000000 /
                        frequency.QuadPart);
}

static void take_discards(WindowsGpuView *view, GpuScene ***scenes, size_t *count) {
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
  WindowsGpuView *view = user;
  return windows_gpu_buffer_age(view->context);
}

static void open_render(void *payload) {
  WindowsGpuView *view = payload;
  if (view->cpu) {
    view->raster = gpu_raster_create(view->failure, sizeof view->failure);
    return;
  }
  view->context = windows_gpu_open(view->window, view->failure, sizeof view->failure);
  if (!view->context) {
    return;
  }
  view->host.user = view;
  view->host.buffer_age = buffer_age;
  view->renderer =
      gpu_renderer_create(&view->host, view->failure, sizeof view->failure);
  if (!view->renderer) {
    windows_gpu_close(view->context);
    view->context = NULL;
  }
}

static void late_render(void *payload);

/* Copies the rows of RECT (left, top, width, height; NULL: all) of the CPU's frame to
 * the window. */
static int present_cpu(WindowsGpuView *view, const int *rect, char *error,
                       size_t capacity) {
  int w, h;
  const uint32_t *pixels = gpu_raster_pixels(view->raster, &w, &h);
  if (!pixels) {
    return 1;
  }
  int r[4] = {0, 0, w, h};
  if (rect) {
    memcpy(r, rect, sizeof r);
  }
  if (r[2] <= 0 || r[3] <= 0) {
    return 1;
  }
  /* A top-down picture of just those rows, so that no source origin is in doubt. */
  BITMAPINFO info = {.bmiHeader = {.biSize = sizeof info.bmiHeader,
                                   .biWidth = w,
                                   .biHeight = -r[3],
                                   .biPlanes = 1,
                                   .biBitCount = 32,
                                   .biCompression = BI_RGB}};
  HDC dc = GetDC(view->window);
  int shown = dc && SetDIBitsToDevice(dc, r[0], r[1], (DWORD)r[2], (DWORD)r[3], r[0], 0,
                                      0, (UINT)r[3], pixels + (size_t)r[1] * w, &info,
                                      DIB_RGB_COLORS) != 0;
  if (dc) {
    ReleaseDC(view->window, dc);
  }
  if (!shown) {
    snprintf(error, capacity, "cannot show the CPU frame (error %lu)", GetLastError());
  }
  return shown;
}

static void render(WindowsGpuView *view, int late) {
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
  destroy_scenes(discard, discards);
  char error[256] = "";
  int result = 0;
  uint64_t started = view->timing ? timing_now() : 0;
  if (failed) {
    gpu_scene_destroy(next);
    return;
  }
  if (!view->renderer && !view->raster) {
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
      /* The CPU's frame outlives a present: an expose only shows it again. */
      result = view->raster ? gpu_raster_draw(view->raster, scene, 0)
                            : gpu_renderer_draw(view->renderer, scene, 0, force);
    }
    if (result < 0) {
      if (view->raster) {
        snprintf(error, sizeof error, "%s", gpu_raster_error(view->raster));
        gpu_raster_forget(view->raster);
      } else {
        snprintf(error, sizeof error, "%s", gpu_renderer_error(view->renderer));
        gpu_renderer_forget(view->renderer);
      }
    }
    if (next) {
      gpu_scene_destroy(view->scene);
      view->scene = next;
    }
    zx_executor_alarm(view->executor, gpu_pace_next(&view->pace, view->scene, &hold),
                      late_render, view);
    int damage[4];
    if (view->raster) {
      int partial = result > 0 && !force && gpu_raster_damage(view->raster, damage);
      if (result >= 0 && (result > 0 || force) &&
          !present_cpu(view, partial ? damage : NULL, error, sizeof error)) {
        result = -1;
      }
    } else if (result > 0 &&
               !windows_gpu_present_region(
                   view->context,
                   gpu_renderer_damage(view->renderer, damage) ? damage : NULL, error,
                   sizeof error)) {
      result = -1;
    }
  }
  if (result < 0) {
    pthread_mutex_lock(&view->lock);
    view->failed = 1;
    snprintf(view->error, sizeof view->error, "%s", error);
    pthread_mutex_unlock(&view->lock);
  }
  if (view->timing && result) {
    fprintf(stderr, "ZX_FRAME\t%" PRIu64 "\t%" PRIu64 "\t%d\n", started, timing_now(),
            result);
  }
}

static void draw_render(void *payload) {
  render(payload, 0);
}

static void late_render(void *payload) {
  render(payload, 1);
}

static void close_render(void *payload) {
  WindowsGpuView *view = payload;
  GpuScene **discard;
  size_t discards;
  pthread_mutex_lock(&view->lock);
  GpuScene *pending = view->pending;
  view->pending = NULL;
  take_discards(view, &discard, &discards);
  pthread_mutex_unlock(&view->lock);
  if (view->renderer && view->render_close) {
    view->render_close();
  }
  gpu_renderer_destroy(view->renderer);
  gpu_raster_destroy(view->raster);
  gpu_scene_destroy(view->scene);
  gpu_scene_destroy(pending);
  destroy_scenes(discard, discards);
  windows_gpu_close(view->context);
}

static int queue_draw(WindowsGpuView *view) {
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

/* Whether the CPU draws: ZIRAN_RENDERER=cpu or gpu decides, else the program's own
 * setting. */
static int cpu_renderer(void) {
  const char *chosen = getenv("ZIRAN_RENDERER");
  if (chosen && *chosen) {
    if (!strcmp(chosen, "cpu") || !strcmp(chosen, "gpu")) {
      return chosen[0] == 'c';
    }
    fprintf(stderr, "windows: ZIRAN_RENDERER is gpu or cpu, not %s\n", chosen);
  }
  return windows_renderer_cpu;
}

WindowsGpuView *windows_gpu_view_open(HWND window, const GpuCapture *capture,
                                      const GpuRenderHost *host,
                                      void (*render_close)(void), char *error,
                                      size_t capacity) {
  WindowsGpuView *view = calloc(1, sizeof *view);
  if (!view) {
    copy_error(error, capacity, "cannot allocate GPU view");
    return NULL;
  }
  view->capture = capture;
  if (host) {
    view->host = *host;
  }
  view->render_close = render_close;
  view->window = window;
  view->cpu = cpu_renderer();
  if (!view->cpu && !windows_gpu_library()) {
    fprintf(stderr, "windows: av_libglesv2.dll is missing, so the CPU draws\n");
    view->cpu = 1;
  }
  const char *timing = getenv("ZIRAN_FRAME_TIMING");
  view->timing = timing && !strcmp(timing, "1");
  pthread_mutex_init(&view->lock, NULL);
  view->pace.interval = 1000.0 / 60;
  ZxExecutorConfig config = {.workers = 1, .capacity = 2, .name = "zx-render"};
  view->executor = zx_executor_create(&config);
  if (!view->executor) {
    copy_error(error, capacity, "cannot create GPU render thread");
    pthread_mutex_destroy(&view->lock);
    free(view);
    return NULL;
  }
  if (zx_executor_submit(view->executor,
                         (ZxTask){.run = open_render, .payload = view})) {
    copy_error(error, capacity, "GPU initialization dispatch failed");
    zx_executor_destroy(view->executor);
    pthread_mutex_destroy(&view->lock);
    free(view);
    return NULL;
  }
  return view;
}

int windows_gpu_view_draw(WindowsGpuView *view, const App *app, int exposed,
                          char *error, size_t capacity) {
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
    next = gpu_scene_capture(app, view->capture, error, capacity);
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

double windows_gpu_view_hold(WindowsGpuView *view, int owner) {
  pthread_mutex_lock(&view->lock);
  double time = zx_executor_clock();
  gpu_hold_add(&view->hold, owner, time);
  pthread_mutex_unlock(&view->lock);
  return time;
}

void windows_gpu_view_present(WindowsGpuView *view) {
  pthread_mutex_lock(&view->lock);
  view->force = 1;
  queue_draw(view);
  pthread_mutex_unlock(&view->lock);
}

void windows_gpu_view_invalidate(WindowsGpuView *view) {
  if (view) {
    view->damage.valid = 0;
  }
}

void windows_gpu_view_close(WindowsGpuView *view) {
  if (!view) {
    return;
  }
  zx_executor_call(view->executor, close_render, view);
  zx_executor_destroy(view->executor);
  pthread_mutex_destroy(&view->lock);
  ui_damage_dispose(&view->damage);
  free(view);
}
