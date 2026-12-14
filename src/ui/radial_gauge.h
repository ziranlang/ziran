#ifndef ZIRAN_RADIAL_GAUGE_H
#define ZIRAN_RADIAL_GAUGE_H

// In-process image provider payload. Geometry is normalized to a 300 unit square.
// Colors use Android ARGB. The host draws at the actual display resolution.
#define RADIAL_GAUGE_MIME "image/x-ziran-radial-gauge"

typedef struct {
  float radius, progress;
  int ticks;
  unsigned int face, ink;
} RadialGauge;
#endif
