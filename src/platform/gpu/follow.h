#ifndef ZIRAN_GPU_FOLLOW_H
#define ZIRAN_GPU_FOLLOW_H
#include "../../ui/glide.h"
#include "scene.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>

/* Contents under a finger while the program is busy. They go with the finger, and glide
 * on when it lets go, by the rules and roundings of src/zx/ui/pan.c, so that they stand
 * where the program will put them. */

static inline const GpuFinger *follow_finger(const AppFollow *f, const GpuHold *hold) {
  for (int i = 0; hold && f->gesture && i < 2; i++) {
    if (hold->finger[i].gesture == f->gesture) {
      return &hold->finger[i];
    }
  }
  return NULL;
}

static inline int follow_limit(const AppFollow *f, int offset) {
  return offset < 0 ? 0 : offset > f->most ? f->most : offset;
}

/* Where the finger has moved the contents. */
static inline int follow_offset(const AppFollow *f, const GpuFinger *finger) {
  float way = (f->finger - (f->down ? finger->y : finger->x)) / f->density;
  return follow_limit(f, f->offset + f->way * (int)way);
}

/* Returns whether the contents glide on from the finger. */
static inline int follow_glide(const AppFollow *f, const GpuFinger *finger, Glide *g) {
  int speed = (int)(f->down ? finger->speed_y : finger->speed_x);
  if (!finger->released || !(f->friction > 0) || abs(speed) <= finger->slowest) {
    return 0;
  }
  ui_glide_start(g, finger->time, f->density, f->friction,
                 (int)lround(follow_offset(f, finger) * (double)f->density),
                 f->way * speed, INT_MIN, INT_MAX, 0);
  return 1;
}

static inline double follow_until(const AppFollow *f, const GpuHold *hold) {
  const GpuFinger *finger = follow_finger(f, hold);
  Glide g;
  if (!finger) {
    return 0;
  }
  double until = follow_glide(f, finger, &g) ? g.since + g.duration : finger->time;
  return finger->stopped > 0 ? fmin(until, finger->stopped) : until;
}

/* The shift from the place in the scene, at TIME. */
static inline float follow_shift(const AppFollow *f, const GpuHold *hold, double time) {
  const GpuFinger *finger = follow_finger(f, hold);
  Glide g;
  if (!finger) {
    return 0;
  }
  int offset = follow_offset(f, finger);
  time = finger->stopped > 0 ? fmin(time, finger->stopped) : time;
  if (time > finger->time && follow_glide(f, finger, &g)) {
    ui_glide_move(&g, time);
    offset = follow_limit(f, (int)lround(g.place / (double)f->density));
  }
  return (float)(f->offset - offset);
}
#endif
