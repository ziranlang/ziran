#!/usr/bin/env python3
"""Exercise Android's production scene queue with the real shared executor.

Only GPU scene allocation and physical presentation are test boundaries. A
condition gate holds presentation; there are no wall-clock latency claims.
"""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def function(source, signature):
    start = source.index(signature)
    body = source.index("{", start)
    end, depth = body + 1, 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


HARNESS = r"""
#include "runtime/threading.h"
#include "platform/gpu/pace.h"
#include "platform/android/input_timing.h"
#include <assert.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

struct GpuScene { int id; };
static struct {
  pthread_mutex_t life, lock;
  ZxExecutor *executor;
  GpuScene *pending, *current;
  GpuQueue queue;
  GpuPace pace;
  GpuHold hold;
  double interval, prepared_swap;
  int touched, asked;
  int queued, finger_queued;
#if ZIRAN_ANDROID_INPUT_TIMING
  uint64_t pending_input, current_input;
#endif
  void *renderer;
} gpu = {.life = PTHREAD_MUTEX_INITIALIZER, .lock = PTHREAD_MUTEX_INITIALIZER};
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int entered, released, presented[4], count, destroyed[4];

static void fail(const char *message) {
  fprintf(stderr, "%s\n", message);
  abort();
}
void gpu_scene_destroy(GpuScene *scene) {
  if (scene) { destroyed[scene->id]++; free(scene); }
}
static void gpu_renderer_forget(void *renderer) { (void)renderer; abort(); }
// Scenes in this fixture have no animations, textures or outstanding fences.
double gpu_scene_time(const GpuScene *scene) { return scene->id; }
int gpu_scene_has_input(const GpuScene *scene, const GpuHold *hold, double shown) {
  (void)scene; (void)hold; (void)shown; return 0;
}
double gpu_scene_next_change(const GpuScene *scene, const GpuHold *hold, double shown) {
  (void)scene; (void)hold; (void)shown; return INFINITY;
}
int gpu_scene_move(GpuScene *scene, double time, const GpuHold *hold) {
  (void)scene; (void)time; (void)hold; return 0;
}
static int wakes;
static GpuHold last;
static void watch(const GpuHold *hold) { last = *hold; wakes++; }
static void gpu_renderer_sweep(void *renderer) { (void)renderer; }
static int present(int force) {
  (void)force;
  assert(zx_executor_is_owner(gpu.executor));
  pthread_mutex_lock(&gate);
  entered = 1;
  pthread_cond_broadcast(&changed);
  while (!released) pthread_cond_wait(&changed, &gate);
  presented[count++] = gpu.current->id;
  pthread_mutex_unlock(&gate);
  return 1;
}

static double now, cost;
static int uploads, releases, interrupt_at;
static double tile_clock(void) { return now; }
static GpuImage *gpu_picture_ready_tile(void) { return (GpuImage *)&uploads; }
static int gpu_renderer_prepare_reveal(void *renderer, const GpuScene *s, double time) {
  (void)renderer; (void)s; (void)time; abort();
}
static int gpu_renderer_prepare_tile(void *renderer, GpuImage *image) {
  (void)renderer;
  assert(image == (GpuImage *)&uploads);
  now += cost;
  if (++uploads == interrupt_at) gpu.finger_queued = 1;
  return 1;
}
void gpu_image_release(GpuImage *image) { assert(image == (GpuImage *)&uploads); releases++; }
#define zx_executor_clock tile_clock
PREPARE_TILES
#undef zx_executor_clock
static void check_tiles(void) {
  gpu.pace.interval = 16;
  gpu.queue.count = 1;
  gpu.queue.times[0] = now = 100;
  prepare_tiles(116);
  prepare_tiles(116);
  assert(uploads == 4); // Only one batch per swap.
  gpu.queue.times[0] = now = 116;
  cost = 1;
  prepare_tiles(132);
  assert(uploads == 6);
  gpu.queue.times[0] = now = 132;
  prepare_tiles(140); // Half a tick left.
  assert(uploads == 6);
  gpu.queue.times[0] = now = 148;
  interrupt_at = 7;
  prepare_tiles(164);
  assert(uploads == 7 && releases == 7);
  gpu.finger_queued = 0;
  gpu.queue.count = 0;
}

PRODUCTION

static GpuScene *scene(int id) {
  GpuScene *result = malloc(sizeof *result);
  assert(result);
  result->id = id;
  return result;
}
static void barrier(void *unused) { (void)unused; }
int main(void) {
  check_tiles();
  android_gpu_submit(scene(1));
  pthread_mutex_lock(&gate);
  while (!entered) pthread_cond_wait(&changed, &gate);
  pthread_mutex_unlock(&gate);

  // These must return while the actual GPU executor is held in presentation.
  // A long burst during a blocked swap takes just one of the six slots.
  for (int i = 0; i < 100; i++) {
    android_gpu_finger(&(GpuFinger){.gesture = 1, .time = i, .y = i});
  }
  android_gpu_finger(&(GpuFinger){.gesture = 1, .released = 1, .time = 101, .y = 100});
  android_gpu_finger(&(GpuFinger){.gesture = 1, .time = 102, .y = 0});
  android_gpu_submit(scene(2));
  android_gpu_submit(scene(3));
  android_gpu_finger(&(GpuFinger){.gesture = 2, .time = 103, .y = 13});
  pthread_mutex_lock(&gpu.lock);
  assert(gpu.pending && gpu.pending->id == 3 && gpu.queued);
  pthread_mutex_unlock(&gpu.lock);
  assert(destroyed[2] == 1);

  pthread_mutex_lock(&gate);
  released = 1;
  pthread_cond_broadcast(&changed);
  pthread_mutex_unlock(&gate);
  assert(!zx_executor_call(gpu.executor, barrier, NULL));
  assert(count == 2 && presented[0] == 1 && presented[1] == 3);
  assert(destroyed[1] == 1 && destroyed[2] == 1 && destroyed[3] == 0);
  assert(!gpu.pending && !gpu.queued && gpu.current->id == 3);
  assert(wakes == 3 && !gpu.finger_queued);
  assert(last.finger[0].gesture == 2 && last.finger[0].y == 13);
  assert(last.finger[1].released && last.finger[1].y == 100 && last.finger[1].stopped == 103);
  android_gpu_finger(&(GpuFinger){.gesture = 2, .time = 104, .y = 27, .released = 1});
  assert(!zx_executor_call(gpu.executor, barrier, NULL));
  assert(wakes == 4 && last.finger[0].released && last.finger[0].y == 27);
  assert(!zx_executor_destroy(gpu.executor));
  gpu_scene_destroy(gpu.current);
  assert(destroyed[3] == 1);
  puts("PASS production Android C scene queue: independent submission, latest scene, ownership");
}
"""


def main():
    source = (ROOT / "src/platform/android/gpu.c").read_text()
    production = "\n\n".join(function(source, signature) for signature in (
        "static void wait_for_gpu(void) {", "static void draw(void *unused) {", "static ZxExecutor *executor(",
        "void android_gpu_submit(", "static void finger_moved(", "void android_gpu_finger(",
    ))
    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        work = Path(directory)
        code, binary = work / "presentation.c", work / "presentation"
        prepare = function(source, "static void prepare_tiles(")
        code.write_text(HARNESS.replace("PREPARE_TILES", prepare).replace("PRODUCTION", production))
        subprocess.run([
            "cc", "-std=c99", "-D_GNU_SOURCE", "-O2", "-Wall", "-Wextra",
            "-Werror", "-pthread", "-Isrc", str(code),
            "src/runtime/threading.c", "src/platform/gpu/pace.c", "-lm", "-o", str(binary),
        ], cwd=ROOT, check=True, timeout=30)
        subprocess.run([str(binary)], check=True, timeout=10)


if __name__ == "__main__":
    main()
