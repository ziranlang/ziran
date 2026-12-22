#include "pace.h"
#include <math.h>

/* A scene that misses this part of its display frame counts as late. The rest is
 * left for drawing. */
#define LATE 0.5

int gpu_pace_scene(GpuPace *p, GpuScene *scene) {
  double time = gpu_scene_time(scene);
  p->held = p->ahead && time <= p->shown;
  if (p->held) {
    /* It describes a moment that has passed. Never move a view back, and never
     * show two pictures in one display frame. */
    gpu_scene_move(scene, p->shown, NULL);
    return 0;
  }
  p->ahead = 0;
  p->shown = time;
  return 1;
}

double gpu_pace_next(const GpuPace *p, const GpuScene *scene, const GpuHold *hold) {
  if (!scene || !(p->interval > 0) ||
      (!p->held && gpu_scene_moves_until(scene, hold) <= p->shown)) {
    return 0;
  }
  return p->shown + p->interval * (1 + LATE);
}

int gpu_pace_due(GpuPace *p, GpuScene *scene, double now, const GpuHold *hold) {
  double frames = floor((now - p->shown) / p->interval - LATE);
  p->shown += p->interval * fmax(1, frames);
  p->ahead = 1;
  int show = gpu_scene_move(scene, p->shown, hold) || p->held;
  p->held = 0;
  return show;
}
