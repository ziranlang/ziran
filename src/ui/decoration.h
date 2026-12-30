#ifndef UI_DECORATION_H
#define UI_DECORATION_H
#include "../bundle_format.h"
#include <math.h>

/* Paints one part of a line. A part that fails ends the line. */
typedef int (*DecorationPart)(void *user, float x, float y, float w, float h);

/* DECORATION, and the lines of MORE in its own style where it has any. */
static inline unsigned decoration_with(unsigned decoration, unsigned more) {
  return more & DECORATION_LINES ? (decoration & DECORATION_LINES) | more : decoration;
}

/* A line that is not solid, from X to X + WIDTH with its top at Y, as React Native
 * draws it on Android. Only what lies between FROM and TO is needed. */
static inline int decoration_line(unsigned decoration, float x, float y, float width,
                                  float from, float to, DecorationPart paint,
                                  void *user) {
  enum { WAVE = 9, STEPS = 8 };

  const float thick = 1.5F, bend = 5.5F, end = fminf(x + width, to);
  const unsigned style = decoration & DECORATION_STYLES;
  if (style == DECORATION_DOUBLE) {
    float left = fmaxf(x, from);
    return end <= left || (paint(user, left, y, end - left, 1) &&
                           paint(user, left, y + 3, end - left, 1));
  }
  const float dash = style == DECORATION_DOTTED ? thick : 4 * thick,
              period = style == DECORATION_WAVY ? WAVE : dash + 2 * thick;
  float at = x + period * floorf(fmaxf(0, from - x) / period);
  for (; at < end; at += period) {
    if (style != DECORATION_WAVY) {
      float left = fmaxf(at, from), right = fminf(at + dash, end);
      if (right > left && !paint(user, left, y, right - left, thick)) {
        return 0;
      }
      continue;
    }
    float last = at;
    for (int i = 1; i <= STEPS; i++) {
      /* The curve with its two bends in the middle of the wave. */
      float t = (i - .5F) / STEPS, u = 1 - t, next = (float)i / STEPS;
      float right = at + WAVE * next * (1.5F * (1 - next) + next * next);
      float left = fmaxf(last, from), stop = fminf(right, end);
      last = right;
      if (stop > left &&
          !paint(user, left, y + 3 * bend * t * u * (u - t), stop - left, thick)) {
        return 0;
      }
    }
  }
  return 1;
}
#endif
