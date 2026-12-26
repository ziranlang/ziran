#include "pace.h"
#include "follow.h"
#include "internal.h"
#include <math.h>
#include <string.h>

/* A scene that misses this part of its display frame counts as late. The rest is
 * left for drawing. */
#define LATE 0.5

/* After the renderer advanced a motion, the runtime can deliver that same
 * tick with a slightly newer timestamp. Keep the replacement for the next
 * tick unless it has fresh input or the animation has stopped. */
static int already_sampled(const GpuPace *p, const GpuScene *scene, const GpuHold *hold,
                           double time) {
  if (time <= p->shown) {
    return 1;
  }
  return time - p->shown < p->interval * LATE &&
         !gpu_scene_has_input(scene, hold, p->shown) &&
         gpu_scene_next_change(scene, hold, time) == time;
}

int gpu_pace_scene(GpuPace *p, GpuScene *scene, const GpuHold *hold) {
  /* The finger may be farther than the program knew. What the hold stopped is at rest
   * in the new scene, or began anew. */
  GpuHold finger = {0};
  if (hold) {
    memcpy(finger.finger, hold->finger, sizeof finger.finger);
  }
  double time = gpu_scene_time(scene);
  p->held = p->ahead && already_sampled(p, scene, hold, time);
  if (!p->held) {
    p->ahead = 0;
    p->gesture = 0;
    p->shown = time;
  }
  gpu_scene_move(scene, fmax(time, p->shown), &finger);
  return !p->held;
}

/* A replacement can rebase a list at the latest finger position, so its
 * transform alone cannot tell whether that position has been displayed. */
static int drag_position(const GpuScene *scene, const GpuHold *hold, int *offset) {
  const GpuFinger *finger = follow_finger(&scene->follow, hold);
  if (!finger || finger->released || finger->stopped) {
    return 0;
  }
  *offset = follow_offset(&scene->follow, finger);
  return finger->gesture;
}

static int captured_glide(const GpuPace *p, const GpuScene *scene,
                          const GpuHold *hold) {
  for (size_t i = 0; i < scene->motion_count; i++) {
    const GpuMotion *m = &scene->motions[i];
    if (m->axis && !m->follows && !(hold && (hold->owners & m->owners)) &&
        scene->poses[m->pose + m->count - 1].time > p->shown) {
      return 1;
    }
  }
  return 0;
}

/* A held animation can spend the grace period uploading its new tiles.
 * A stationary replacement during a drag still needs the next finger
 * sample. Drawing that replacement early repeats the previous position. */
static double grace_ticks(const GpuPace *p, const GpuScene *scene,
                          const GpuHold *hold) {
  int offset;
  if (p->held && p->gesture && drag_position(scene, hold, &offset) == p->gesture &&
      offset != p->offset) {
    return 0;
  }
  if (gpu_scene_has_input(scene, hold, p->shown)) {
    return 0;
  }
  /* A captured list curve already supplies the next position. Adding grace
   * after a replacement was drawn on time would turn a 16 ms step into a
   * 24 ms gap. Keep the normal wait for a held finger or a stopped list. */
  if (captured_glide(p, scene, hold)) {
    return 0;
  }
  return p->held && gpu_scene_next_change(scene, hold, p->shown) == p->shown ? 0 : LATE;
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
  double grace = idle ? LATE : grace_ticks(p, scene, hold);
  return p->shown + p->interval * (idle + 1 + grace);
}

double gpu_pace_after_swap(const GpuPace *p, const GpuScene *scene, const GpuHold *hold,
                           const GpuQueue *queue) {
  double due = gpu_pace_next(p, scene, hold);
  if (!due || !queue->count) {
    return due;
  }
  /* A blocked swap can leave the next alarm already due. Give the display
   * half a tick to consume the queue before sampling another glide pose.
   * Fresh input and new captures can still wake the worker immediately. */
  double ready = queue->times[queue->count - 1] + p->interval * 0.5;
  if (ready > due && captured_glide(p, scene, hold) &&
      !gpu_scene_has_input(scene, hold, p->shown)) {
    return ready;
  }
  return due;
}

int gpu_pace_due(GpuPace *p, GpuScene *scene, double now, const GpuHold *hold) {
  double grace = grace_ticks(p, scene, hold);
  double frames = floor((now - p->shown) / p->interval - grace);
  p->shown += p->interval * fmax(1, frames);
  p->ahead = 1;
  int show = gpu_scene_move(scene, p->shown, hold) || p->held;
  if (show) {
    p->gesture = drag_position(scene, hold, &p->offset);
  }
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
