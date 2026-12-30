#ifndef GPU_DECORATION_H
#define GPU_DECORATION_H
#include "../../ui/decoration.h"
#include "scene.h"

typedef struct {
  GpuBuilder *builder;
  const AppText *text;
} GpuDecoration;

static inline int gpu_decoration_part(void *user, float x, float y, float w, float h) {
  const GpuDecoration *line = user;
  const AppText *text = line->text;
  if (text->clip_w > 0) {
    float bottom = fminf(y + h, (float)(text->clip_y + text->clip_h));
    y = fmaxf(y, (float)text->clip_y);
    h = bottom - y;
  }
  return h <= 0 || gpu_builder_line(line->builder, x, y, w, h, text->decoration_color);
}

/* A line of TEXT with another style than solid. */
static inline int gpu_decoration_line(GpuBuilder *b, const AppText *text, float y,
                                      float width) {
  GpuDecoration line = {b, text};
  float from = text->clip_w > 0 ? (float)text->clip_x : -INFINITY,
        to = text->clip_w > 0 ? (float)(text->clip_x + text->clip_w) : INFINITY;
  return decoration_line(text->decoration, (float)text->x, y, width, from, to,
                         gpu_decoration_part, &line);
}
#endif
