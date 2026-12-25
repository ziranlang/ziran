#ifndef ZIRAN_GPU_RGBA_H
#define ZIRAN_GPU_RGBA_H
#include "../../app.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Raw straight RGBA from a module canvas: little-endian dimensions, then pixels. */
static inline int gpu_rgba_dimensions(const AppImage *source, int *w, int *h) {
  if (!source->bytes || source->length < 8) {
    return 0;
  }
  const unsigned char *b = source->bytes;
  unsigned width = b[0] | b[1] << 8 | b[2] << 16 | (unsigned)b[3] << 24;
  unsigned height = b[4] | b[5] << 8 | b[6] << 16 | (unsigned)b[7] << 24;
  if (!width || !height || width > 16384 || height > 16384 ||
      (uint64_t)width * height > 16777216 ||
      source->length - 8 != (size_t)width * height * 4) {
    return 0;
  }
  *w = (int)width;
  *h = (int)height;
  return 1;
}

static inline unsigned char *gpu_decode_rgba(const AppImage *source, int *w, int *h) {
  if (!gpu_rgba_dimensions(source, w, h)) {
    return NULL;
  }
  unsigned char *rgba = malloc(source->length - 8);
  if (rgba) {
    memcpy(rgba, source->bytes + 8, source->length - 8);
  }
  return rgba;
}

#endif
