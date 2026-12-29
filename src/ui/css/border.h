#ifndef ZIRAN_CSS_BORDER_H
#define ZIRAN_CSS_BORDER_H
#include "css.h"
#include "numeric.h"
int css_border_corner_sequence(const char *, const Style *, int[4]);
int css_border_declaration(const char *, const char *, Style *, const Style *,
                           const CssNumericContext *);
int css_border_width(const Style *, int side);
void css_resolve_radii(float[8], unsigned, int, int);
void css_border_radii(const Style *, int, int, float[8]);
void css_border_prepare(const Style *, int, int, unsigned long, CssBorderPaint *);
/* The shadows around a box; the painter of its border draws those inside of it. */
BoxShadows css_outer_shadows(const Style *);
/* Sizes in CSS pixels become sizes in pixels of a denser display. */
void css_border_scale(CssBorderPaint *, struct CssGradient *, float);
struct AppRect;
/* The same bounded tile painter is used by the native X11 and Android hosts. */
int css_border_raster(const struct AppRect *, int, int, unsigned, unsigned, uint32_t *,
                      unsigned, int);
#endif
