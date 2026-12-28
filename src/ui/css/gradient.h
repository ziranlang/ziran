#ifndef ZIRAN_CSS_GRADIENT_H
#define ZIRAN_CSS_GRADIENT_H
#include "color.h"
#include "numeric.h"
#include <stdint.h>

enum { CSS_GRADIENT_STOPS = 64 };

typedef struct {
  uint32_t color; /* Unpremultiplied ARGB. */
  CssNumeric position, hint;
  unsigned char positioned, hinted;
} CssGradientStop;

typedef struct CssGradient {
  int kind, repeating, linear_light;
  int direction_x, direction_y, circle, extent, explicit_size;
  double angle;
  CssNumeric center[2], radius[2];
  unsigned char from_end[2];
  unsigned count;
  CssGradientStop stops[CSS_GRADIENT_STOPS];
} CssGradient;

typedef struct {
  const CssGradient *gradient;
  double center_x, center_y, axis_x, axis_y, length, radius_x, radius_y;
  double positions[CSS_GRADIENT_STOPS], hints[CSS_GRADIENT_STOPS];
} CssGradientPaint;

/* Parses one gradient image. Output is unchanged on invalid input. */
int css_position_read(const char *, const CssNumericContext *, CssNumeric[2],
                      unsigned char[2]);
int css_gradient_read(const char *, const Style *, const Style *,
                      const CssNumericContext *, CssGradient *);
/* Interned computed background images are released with the stylesheet. */
int css_gradient_declaration(const char *, const char *, Style *, const Style *,
                             const CssNumericContext *, int);
void css_gradient_reset(void);
int css_gradient_prepare(const CssGradient *, double, double, CssGradientPaint *);
uint32_t css_gradient_sample(const CssGradientPaint *, double, double);
/* The colors of COUNT pixels from X,Y on. */
void css_gradient_row(const CssGradientPaint *, double x, double y, unsigned count,
                      uint32_t *);
void css_gradient_raster(const CssGradientPaint *, int, int, unsigned, unsigned,
                         uint32_t *, unsigned, int);

#endif
