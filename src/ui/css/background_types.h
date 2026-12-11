#ifndef ZIRAN_CSS_BACKGROUND_TYPES_H
#define ZIRAN_CSS_BACKGROUND_TYPES_H

/* One gradient layer; flag bits distinguish omitted values from explicit zero. */
typedef struct {
  float position[2], size[2];
  unsigned char percent, from_end, size_percent, size_set;
  unsigned char repeat[2], origin, clip, set;
} CssBackground;

typedef struct {
  float origin[2], area[2], size[2], offset[2], clip[4];
  unsigned char repeat[2];
} CssBackgroundPaint;
#endif
