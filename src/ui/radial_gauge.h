#ifndef ZIRAN_RADIAL_GAUGE_H
#define ZIRAN_RADIAL_GAUGE_H

// In-process image provider payload. Geometry is normalized to a 300 unit square.
// Colors use Android ARGB. The host draws at the actual display resolution.
#define RADIAL_GAUGE_MIME "image/x-ziran-radial-gauge"

typedef struct {
  float radius, progress;
  int ticks;
  unsigned int face, ink;
  int value; // -1 omits the centered counter.
  float text_size;
  unsigned int text_color;
} RadialGauge;

/* With ink in the face colour and no ticks, counter or progress, the gauge is one
 * opaque circle: a renderer can draw it without painting a bitmap. */
static inline int radial_gauge_is_disc(const RadialGauge *gauge) {
  return gauge->face >> 24 == 255 && gauge->ink == gauge->face && gauge->ticks == 0 &&
         gauge->value < 0 && gauge->progress == 0 && gauge->radius >= 15 &&
         gauge->radius <= 150;
}
#endif
