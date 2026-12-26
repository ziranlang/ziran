#include "pace.h"
#include <math.h>
#include <string.h>

/* A scene that misses this part of its display frame counts as late. The rest is
 * left for drawing. */
#define LATE 0.5

int gpu_pace_scene(GpuPace *p, GpuScene *scene, const GpuHold *hold) {
  /* The finger may be farther than the program knew. What the hold stopped is at rest
   * in the new scene, or began anew. */
  GpuHold finger = {0};
  if (hold) {
    memcpy(finger.finger, hold->finger, sizeof finger.finger);
  }
  double time = gpu_scene_time(scene);
  p->held = p->ahead && time <= p->shown;
  if (p->held) {
    /* It describes a moment that has passed. Never move a view back, and never
     * show two pictures in one display frame. */
    gpu_scene_move(scene, p->shown, &finger);
    return 0;
  }
  p->ahead = 0;
  p->shown = time;
  gpu_scene_move(scene, time, &finger);
  return 1;
}

double gpu_pace_next(const GpuPace *p, const GpuScene *scene, const GpuHold *hold) {
  if (!scene || !(p->interval > 0)) {
    return 0;
  }
  double next = p->held ? p->shown : gpu_scene_next_change(scene, hold, p->shown);
  if (!isfinite(next)) {
    return 0;
  }
  double idle = floor((next - p->shown) / p->interval);
  /* A newer finger position is already available to this scene. Waiting
   * another half interval for the program can miss the next scanout. */
  double grace = !idle && gpu_scene_has_input(scene, hold, p->shown) ? 0 : LATE;
  return p->shown + p->interval * (idle + 1 + grace);
}

int gpu_pace_due(GpuPace *p, GpuScene *scene, double now, const GpuHold *hold) {
  double grace = gpu_scene_has_input(scene, hold, p->shown) ? 0 : LATE;
  double frames = floor((now - p->shown) / p->interval - grace);
  p->shown += p->interval * fmax(1, frames);
  p->ahead = 1;
  int show = gpu_scene_move(scene, p->shown, hold) || p->held;
  p->held = 0;
  return show;
}

/* A picture that takes longer than this no longer holds up the next one. */
#define PATIENCE 250

void gpu_queue_clear(GpuQueue *q) {
  while (q->count) {
    q->drop(q->pictures[--q->count]);
  }
}

void gpu_queue_add(GpuQueue *q, void *picture) {
  if (q->count == 2) {
    q->drop(q->pictures[0]);
    q->pictures[0] = q->pictures[1];
    q->times[0] = q->times[1];
    q->count = 1;
  }
  q->pictures[q->count] = picture;
  q->times[q->count++] = q->clock();
}

void gpu_queue_wait(GpuQueue *q, double interval) {
  if (!(interval > 0) || !q->count) {
    return;
  }
  if (q->count == 2 && !q->done(q->pictures[0], 0)) {
    q->behind = 1;
  }
  if (!q->behind) {
    return;
  }
  int last = q->count - 1;
  /* A completed newest fence means all earlier submissions have caught up.
   * Resume overlapping work immediately, even after a long idle gap. */
  if (q->done(q->pictures[last], 0)) {
    q->behind = 0;
    gpu_queue_clear(q);
    return;
  }
  double start = q->times[last], remaining = PATIENCE;
  if (last && !q->done(q->pictures[0], 0)) {
    double before = q->clock();
    q->done(q->pictures[0], remaining);
    start = q->clock();
    remaining = fmax(0, PATIENCE - (start - before));
  }
  /* The wait limit applies to the entire queue, including a stalled GPU. */
  int finished = q->done(q->pictures[last], remaining);
  q->behind = !finished || q->clock() - start > interval;
  if (q->behind) {
    gpu_queue_clear(q);
  }
}
