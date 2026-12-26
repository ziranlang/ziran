#!/usr/bin/env python3
"""A window resized during a swap is drawn again at its new size.

EGL may report the new size only after the swap, and no other frame may follow.
"""
import importlib.util
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location(
    "presentation_queue", Path(__file__).with_name("presentation-queue.py"))
queue = importlib.util.module_from_spec(spec)
spec.loader.exec_module(queue)

HARNESS = r"""
#include "runtime/threading.h"
#include <assert.h>
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

typedef void *GLsync;
static int condition_marker;
enum { GL_SYNC_GPU_COMMANDS_COMPLETE = 1 };
static GLsync glFenceSync(int condition, int flags) {
  assert(condition == GL_SYNC_GPU_COMMANDS_COMPLETE && !flags);
  return &condition_marker;
}
static void gpu_queue_add(int *queue, GLsync fence) {
  assert(fence == &condition_marker);
  (*queue)++;
}
static int gpu_scene_usable(int scene) { return scene != 0; }
static void (*android_gpu_ask)(void);
typedef int EGLint;
typedef int EGLBoolean;
typedef void ANativeWindow;
enum { EGL_NO_SURFACE, EGL_WIDTH, EGL_HEIGHT, EGL_CONTEXT_LOST };
static struct {
  pthread_mutex_t lock;
  int renderer, current, surface, display, asked, queue;
  int width, height, presented_width, presented_height, queued;
  ZxExecutor *executor;
  EGLBoolean (*swap_damage)(int, int, const EGLint *, int);
  ANativeWindow *window;
} gpu = {.lock = PTHREAD_MUTEX_INITIALIZER, .renderer = 1, .current = 1, .surface = 1};
static int window_height = 1200, reported = 1200, viewport, draws, swaps;
static int resizing, lose, lost, depth, deepest;

static void fail(const char *message) { fprintf(stderr, "%s\n", message); abort(); }
static int eglQuerySurface(int display, int surface, int name, EGLint *value) {
  (void)display; (void)surface;
  if (lost) return 0;
  *value = name == EGL_WIDTH ? 720 : reported;
  return 1;
}
static int eglSwapBuffers(int display, int surface) {
  (void)display; (void)surface;
  swaps++;
  if (resizing) { resizing--; window_height--; }
  if (lose) { lost = 1; }
  reported = window_height; /* The swap takes the next buffer in the new size. */
  return 1;
}
static int eglGetError(void) { return 0; }
static void gpu_renderer_viewport(int r, int w, int h) { (void)r; (void)w; viewport = h; }
static int gpu_renderer_draw(int r, int scene, int x, int force) {
  (void)r; (void)scene; (void)x;
  draws += force;
  if (depth > deepest) deepest = depth;
  return force;
}
static const char *gpu_renderer_error(int r) { (void)r; return ""; }
static int gpu_renderer_damage(int r, int *rect) { (void)r; (void)rect; return 0; }
static void destroy_context(int lost) { (void)lost; }
static void create_context(void) {}
static void bind_window(void) {}
static int present(int force);

PRODUCTION

static void draw(void *unused) {
  (void)unused;
  pthread_mutex_lock(&gpu.lock);
  gpu.queued = 0;
  pthread_mutex_unlock(&gpu.lock);
  depth++;
  present(0);
  depth--;
}
static void first(void *unused) { (void)unused; depth++; present(1); depth--; }
static void idle(void *unused) { (void)unused; }
static void settle(void *run) {
  if (run) assert(!zx_executor_call(gpu.executor, first, NULL));
  /* Each call waits for the frame queued before it. */
  for (int i = 0; i < 300; i++) assert(!zx_executor_call(gpu.executor, idle, NULL));
}
int main(void) {
  ZxExecutorConfig config = {.workers = 1, .capacity = 4, .name = "size"};
  gpu.executor = zx_executor_create(&config);
  assert(gpu.executor);
  settle(gpu.executor);
  assert(swaps == 1 && viewport == 1200);
  window_height = 700; /* The keyboard opens. */
  settle(gpu.executor);
  assert(viewport == 700 && gpu.presented_height == 700 && swaps == 3);
  settle(NULL);
  assert(swaps == 3 && draws == 3);
  resizing = 200; /* Every swap finds another size, as while a window is dragged. */
  settle(gpu.executor);
  assert(viewport == 500 && gpu.presented_height == 500);
  assert(deepest == 1); /* No frame is drawn inside another. */
  lose = 1; /* The surface disappears during the swap; that must not end the app. */
  settle(gpu.executor);
  assert(lost && !gpu.queued && gpu.queue == swaps);
  assert(!zx_executor_destroy(gpu.executor));
  puts("PASS a window resized during a swap is drawn again at its new size");
}
"""


def main():
    source = (ROOT / "src/platform/android/gpu.c").read_text()
    production = "static void draw(void *unused);\n" + "\n\n".join(
        queue.function(source, signature)
        for signature in ("static void present_later(void)", "static int present(int force)"))
    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        code, binary = Path(directory) / "size.c", Path(directory) / "size"
        code.write_text(HARNESS.replace("PRODUCTION", production))
        subprocess.run(["cc", "-std=c99", "-D_GNU_SOURCE", "-O2", "-Wall", "-Wextra",
                        "-pthread", "-Isrc", str(code), "src/runtime/threading.c",
                        "-o", str(binary)], cwd=ROOT, check=True, timeout=30)
        subprocess.run([str(binary)], check=True, timeout=10)


if __name__ == "__main__":
    main()
