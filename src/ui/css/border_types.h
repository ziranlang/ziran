#ifndef ZIRAN_CSS_BORDER_TYPES_H
#define ZIRAN_CSS_BORDER_TYPES_H
#include <math.h>
#include <stdint.h>
#include "background_types.h"

/* Up to three CSS shadow layers. COLOR is ARGB. */
typedef struct {
  short x, y, blur, spread;
  uint32_t color, inset;
} BoxShadow;

typedef struct {
  unsigned char count;
  BoxShadow layers[3];
} BoxShadows;

/* The corners of a shadow grow with it, but those of a square box stay square and those
 * of an almost square one stay almost square. */
static inline float css_shadow_radius(float radius, float spread) {
  if (spread <= 0 || radius >= spread) {
    return fmaxf(0, radius + spread);
  }
  float sharp = radius / spread - 1;
  return radius + spread * (1 + sharp * sharp * sharp);
}

enum {
  CSS_BORDER_NONE,
  CSS_BORDER_HIDDEN,
  CSS_BORDER_DOTTED,
  CSS_BORDER_DASHED,
  CSS_BORDER_SOLID,
  CSS_BORDER_DOUBLE,
  CSS_BORDER_GROOVE,
  CSS_BORDER_RIDGE,
  CSS_BORDER_INSET,
  CSS_BORDER_OUTSET
};

/* Radii are TL, TR, BR, BL pairs; percentages retain their separate axes. */
typedef struct {
  float radius[8], shape[4];
  unsigned char shape_set;
  unsigned char percent, radius_set, style[4], style_set, current_color;
} CssBorder;

typedef struct {
  float radius[8], width[4], shape[4];
  uint32_t color[4];
  unsigned char style[4], active;
  CssBackgroundPaint background;
  BoxShadows inset; /* between the background and the border */
} CssBorderPaint;
#endif
