#ifndef ZIRAN_PLATFORM_DPI_H
#define ZIRAN_PLATFORM_DPI_H
#include <math.h>

/* Layout units and device pixels of a desktop window; a scale of 100 % is 96 DPI. A
 * size rounds down to pixels and up to units, so a size goes to pixels and back
 * unchanged and the content covers the last pixel. */
static inline int dpi_pixels(int units, unsigned dpi) {
  return (int)((long long)units * dpi / 96);
}

static inline int dpi_units(int pixels, unsigned dpi) {
  return (int)((pixels * 96LL + dpi - 1) / dpi);
}

/* The layout unit under the middle of a pixel. Boxes round their edges up when those
 * lie in the middle, so such a pixel shows the unit before the edge. */
static inline int dpi_point(int pixel, unsigned dpi) {
  return (int)ceil((pixel + .5) * 96 / dpi) - 1;
}

/* A place or a display's size, to the nearest. */
static inline int dpi_place_pixels(int units, unsigned dpi) {
  return (int)floor((double)units * dpi / 96 + .5);
}

static inline int dpi_place_units(int pixels, unsigned dpi) {
  return (int)floor(pixels * 96. / dpi + .5);
}
#endif
