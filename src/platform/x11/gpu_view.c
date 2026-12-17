#include "gpu_view.h"
#include "../../runtime/threading.h"
#include "../../ui/damage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct X11GpuView {
  ZxExecutor *executor;
  GpuCapture capture;
  GpuRenderHost host;
  void (*render_close)(void);
  UiDamage damage;
  char *display;
  Window window;
  X11Gpu *context;
  GpuRenderer *renderer;
  GpuScene *scene;
  char failure[256];
};

typedef struct {
  X11GpuView *view;
  GpuScene *next;
  int force, result;
  char error[256];
} Command;

static void open_render(void *payload) {
  X11GpuView *view = payload;
  view->context =
      x11_gpu_open(view->display, view->window, view->failure, sizeof view->failure);
  if (!view->context) {
    return;
  }
  view->renderer =
      gpu_renderer_create(&view->host, view->failure, sizeof view->failure);
  if (!view->renderer) {
    x11_gpu_close(view->context);
    view->context = NULL;
  }
}

static void draw_render(void *payload) {
  Command *command = payload;
  X11GpuView *view = command->view;
  if (!view->renderer) {
    command->result = -1;
    snprintf(command->error, sizeof command->error, "%s",
             view->failure[0] ? view->failure : "GPU renderer is unavailable");
    gpu_scene_destroy(command->next);
    command->next = NULL;
    return;
  }
  GpuScene *next = command->next ? command->next : view->scene;
  command->result = gpu_renderer_draw(view->renderer, next, 0, command->force);
  if (command->result < 0) {
    snprintf(command->error, sizeof command->error, "%s",
             gpu_renderer_error(view->renderer));
    gpu_renderer_forget(view->renderer);
  }
  if (command->next) {
    gpu_scene_destroy(view->scene);
    view->scene = command->next;
  }
  if (command->result > 0 &&
      !x11_gpu_present(view->context, command->error, sizeof command->error)) {
    command->result = -1;
  }
}

static void close_render(void *payload) {
  X11GpuView *view = payload;
  if (view->renderer && view->render_close) {
    view->render_close();
  }
  gpu_renderer_destroy(view->renderer);
  gpu_scene_destroy(view->scene);
  x11_gpu_close(view->context);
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
  if (capture) {
    view->capture = *capture;
  }
  if (host) {
    view->host = *host;
  }
  view->render_close = render_close;
  view->window = window;
  view->display = strdup(display);
  if (!view->display) {
    copy_error(error, capacity, "cannot allocate GPU view");
    free(view);
    return NULL;
  }
  ZxExecutorConfig config = {.workers = 1, .capacity = 2, .name = "ZX render"};
  view->executor = zx_executor_create(&config);
  if (!view->executor) {
    copy_error(error, capacity, "cannot create GPU render thread");
    free(view->display);
    free(view);
    return NULL;
  }
  if (zx_executor_submit(view->executor,
                         (ZxTask){.run = open_render, .payload = view})) {
    copy_error(error, capacity, "GPU initialization dispatch failed");
    zx_executor_destroy(view->executor);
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
  AppClip damage;
  int changed = ui_damage_update(&view->damage, app, &damage);
  if (!changed && !exposed) {
    return 0;
  }
  Command command = {.view = view, .force = exposed};
  if (changed) {
    command.next = gpu_scene_capture(app, &view->capture, error, capacity);
    if (!command.next) {
      view->damage.valid = 0;
      return -1;
    }
  }
  if (zx_executor_call(view->executor, draw_render, &command)) {
    gpu_scene_destroy(command.next);
    view->damage.valid = 0;
    copy_error(error, capacity, "GPU submission dispatch failed");
    return -1;
  }
  if (command.result < 0) {
    view->damage.valid = 0;
    copy_error(error, capacity, command.error);
  }
  return command.result;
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
  ui_damage_dispose(&view->damage);
  free(view->display);
  free(view);
}
