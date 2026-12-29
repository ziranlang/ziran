#ifndef ZIRAN_UI_SVG_H
#define ZIRAN_UI_SVG_H
#include <stddef.h>
#include <stdint.h>
#include "../app.h"

typedef struct {
  float x, y, move;
} SvgPoint;

typedef struct {
  double offset;
  uint32_t color;
} SvgColorStop;

typedef struct {
  double x1, y1, x2, y2;
  size_t count;
  SvgColorStop stops[];
} SvgGradient;

typedef struct {
  SvgPoint *points;
  size_t count;
  uint32_t fill, stroke;
  float stroke_width;
  int closed, ellipse, cap, join;
  SvgGradient *fill_gradient, *stroke_gradient;
} SvgPath;

typedef struct SvgImage {
  SvgPath *paths;
  size_t count;
} SvgImage;
typedef struct SvgNode SvgNode;
struct Bundle;
SvgNode *svg_create(const char *tag);
void svg_attribute(SvgNode *, const char *name, const char *value);
void svg_dispose(SvgNode *);
int svg_hit(const struct Bundle *, int index, int x, int y);
void svg_layout(struct Bundle *, int index, int x, int y, int width, int height,
                unsigned long color);
#endif
