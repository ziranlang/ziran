#ifndef ZIRAN_CSS_BACKGROUND_H
#define ZIRAN_CSS_BACKGROUND_H
#include "gradient.h"
#include "background_types.h"
int css_background_declaration(const char *, const char *, Style *, const Style *,
                               const CssNumericContext *, int);
void css_background_prepare(const Style *, int, int, const float[4],
                            CssBackgroundPaint *);
/* The colors of COUNT pixels from X,Y on. */
void css_background_row(const CssBackgroundPaint *, const CssGradientPaint *, double x,
                        double y, unsigned count, uint32_t *pixels);
uint32_t css_background_sample(const CssBackgroundPaint *, const CssGradientPaint *,
                               double, double);
#endif
