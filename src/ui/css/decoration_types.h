#ifndef ZIRAN_CSS_DECORATION_TYPES_H
#define ZIRAN_CSS_DECORATION_TYPES_H
#include <stdint.h>

typedef struct {
  unsigned char width, style, set, current;
  uint32_t color;
} CssOutline;

typedef struct {
  short offset[3][2], blur[3], spread[3];
  uint32_t color[3];
  unsigned char count[5], none, current, set, inset; /* bits of the layers */
} CssShadowValues;
#endif
