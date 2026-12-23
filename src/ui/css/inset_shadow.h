#ifndef ZIRAN_CSS_INSET_SHADOW_H
#define ZIRAN_CSS_INSET_SHADOW_H
#include "border_types.h"
#include <math.h>
#include <stdlib.h>

/* An inset shadow covers the inside of the border except for a hole: that same shape,
 * smaller by the spread, moved by the offset, with an edge as soft as the blur. */
typedef struct {
  float left, top, right, bottom, radius[8], sigma; /* sigma: half the blur */
  float *across; /* how much of the hole each column of the tile has */
  float down;    /* the same for the row that is drawn */
  uint32_t color;
} InsetHole;

typedef struct {
  int count, x;
  float y;
  InsetHole holes[3];
} InsetShadows;

/* The part of a pixel around AT that lies between LOW and HIGH. */
static inline float inset_part(float at, float low, float high, float sigma) {
  if (!(high > low)) {
    return 0;
  }
  if (sigma > 0) {
    float unit = sigma * 1.41421356f;
    return (erff((high - at) / unit) - erff((low - at) / unit)) / 2;
  }
  return fmaxf(0, fminf(1, fminf(high, at + .5f) - fmaxf(low, at - .5f)));
}

/* The left and right end of the hole at the height Y. */
static inline void inset_ends(const InsetHole *h, float y, float *left, float *right) {
  *left = h->left;
  *right = h->right;
  for (int i = 0; i < 4; i++) {
    float rx = h->radius[2 * i], ry = h->radius[2 * i + 1];
    float into = i < 2 ? h->top + ry - y : y - (h->bottom - ry);
    if (rx > 0 && ry > 0 && into > 0) {
      float v = fminf(1, into / ry), cut = rx * (1 - sqrtf(1 - v * v));
      if (i == 0 || i == 3) {
        *left = fmaxf(*left, h->left + cut);
      } else {
        *right = fminf(*right, h->right - cut);
      }
    }
  }
}

/* Whether a round corner of the hole changes the pixel at X, Y. */
static inline int inset_round(const InsetHole *h, float x, float y) {
  float reach = 3 * h->sigma + 1;
  for (int i = 0; i < 4; i++) {
    float rx = h->radius[2 * i], ry = h->radius[2 * i + 1];
    float dx = i == 0 || i == 3 ? x - (h->left + rx) : h->right - rx - x;
    float dy = i < 2 ? y - (h->top + ry) : h->bottom - ry - y;
    if (rx > 0 && ry > 0 && dx < reach && dy < reach) {
      return 1;
    }
  }
  return 0;
}

static inline float inset_hole(const InsetHole *h, int column, float x, float y) {
  enum { STEPS = 16 };

  if (!inset_round(h, x, y)) {
    return h->across[column] * h->down;
  }
  float reach = h->sigma > 0 ? 4 * h->sigma : .5f;
  float from = fmaxf(h->top, y - reach), to = fminf(h->bottom, y + reach), part = 0;
  for (int i = 0; i < STEPS && to > from; i++) {
    float a = from + (to - from) * i / STEPS, b = from + (to - from) * (i + 1) / STEPS;
    float left, right;
    inset_ends(h, (a + b) / 2, &left, &right);
    part += inset_part(y, a, b, h->sigma) * inset_part(x, left, right, h->sigma);
  }
  return part;
}

/* How far from the inside of the border an inset shadow can reach. */
static inline float inset_reach(const CssBorderPaint *b) {
  float reach = 0;
  for (int i = 0; i < b->inset.count; i++) {
    const BoxShadow *s = &b->inset.layers[i];
    reach = fmaxf(reach, s->spread + fmaxf(abs(s->x), abs(s->y)) + 1.5f * s->blur + 1);
  }
  return reach;
}

static inline void inset_close(InsetShadows *s) {
  if (s->count) {
    free(s->holes[0].across);
  }
}

/* Prepares the tile of COLUMNS pixels at X in a box of W by H. INNER has the corners of
 * the inside of the border. Returns 0 only when memory is out. */
static inline int inset_open(InsetShadows *s, const CssBorderPaint *b, int w, int h,
                             const float inner[8], int x, unsigned columns) {
  s->count = b->inset.count;
  s->x = x;
  float *across = s->count ? malloc(s->count * columns * sizeof *across) : NULL;
  if (s->count && !across) {
    s->count = 0;
    return 0;
  }
  for (int i = 0; i < s->count; i++) {
    const BoxShadow *shadow = &b->inset.layers[i];
    float spread = shadow->spread;
    InsetHole *hole = &s->holes[i];
    *hole = (InsetHole){.left = b->width[3] + shadow->x + spread,
                        .top = b->width[0] + shadow->y + spread,
                        .right = w - b->width[1] + shadow->x - spread,
                        .bottom = h - b->width[2] + shadow->y - spread,
                        .sigma = shadow->blur / 2.f,
                        .across = across + (size_t)i * columns,
                        .color = shadow->color};
    for (int k = 0; k < 8; k++) {
      hole->radius[k] = css_shadow_radius(inner[k], -spread);
    }
    for (unsigned k = 0; k < columns; k++) {
      hole->across[k] = inset_part(x + k + .5f, hole->left, hole->right, hole->sigma);
    }
  }
  return 1;
}

static inline void inset_row(InsetShadows *s, float y) {
  s->y = y;
  for (int i = 0; i < s->count; i++) {
    InsetHole *hole = &s->holes[i];
    hole->down = inset_part(y, hole->top, hole->bottom, hole->sigma);
  }
}
#endif
