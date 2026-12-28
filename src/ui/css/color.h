#ifndef ZIRAN_CSS_COLOR_H
#define ZIRAN_CSS_COLOR_H
#include "css.h"
/* Native hosts currently consume 8-bit sRGB. Conversion clips to that gamut. */
int css_color(const char *, const Style *, const Style *, unsigned *, unsigned *);
void css_display_p3_to_srgb(double rgb[3]);
#endif
