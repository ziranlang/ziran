#include "internal.h"
#include <math.h>
#include <string.h>

/* Paint-time CSS transforms and basic-shape clips. The cascade resolves a
 * transform list into one matrix and a circle into a center and radius;
 * layout bakes them into the finished paint commands of the element's own
 * subtree. A transform applies when it maps the painted boxes exactly onto
 * integer axis-aligned pixel edges, which covers translations, quarter
 * turns and box scaling; other matrices stay unapplied rather than
 * approximating pixels the engine cannot fill without antialiasing. */

#define TRANSFORM_EPSILON 1e-6

static double shape_axis(unsigned char mode, float value, float extent) {
  if (mode == 1) {
    return value;
  }
  if (mode == 2) {
    return extent * value / 100.0;
  }
  return extent / 2.0;
}

/* Integer pixel edges of the transformed box, or zero when the matrix
 * shears the box or lands its corners off the pixel grid. */
static int transform_rect_exact(const float *m, double x, double y, double w, double h,
                                int out[4]) {
  double a = m[0], b = m[1], c = m[2], d = m[3];
  if (fabs(a) > TRANSFORM_EPSILON && fabs(b) > TRANSFORM_EPSILON) {
    return 0;
  }
  if (fabs(c) > TRANSFORM_EPSILON && fabs(d) > TRANSFORM_EPSILON) {
    return 0;
  }
  if ((fabs(a) <= TRANSFORM_EPSILON && fabs(b) <= TRANSFORM_EPSILON) ||
      (fabs(c) <= TRANSFORM_EPSILON && fabs(d) <= TRANSFORM_EPSILON)) {
    return 0;
  }
  static const double corner[4][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
  double edges[4] = {1e18, 1e18, -1e18, -1e18};
  for (int i = 0; i < 4; i++) {
    double bx = x + corner[i][0] * w, by = y + corner[i][1] * h;
    double px = a * bx + c * by + m[4];
    double py = b * bx + d * by + m[5];
    if (px < edges[0]) {
      edges[0] = px;
    }
    if (py < edges[1]) {
      edges[1] = py;
    }
    if (px > edges[2]) {
      edges[2] = px;
    }
    if (py > edges[3]) {
      edges[3] = py;
    }
  }
  for (int i = 0; i < 4; i++) {
    double nearest = floor(edges[i] + 0.5);
    if (fabs(edges[i] - nearest) > TRANSFORM_EPSILON) {
      return 0;
    }
    out[i] = (int)nearest;
  }
  return 1;
}

/* Outward integer bounds of the transformed box, always applicable. */
static void transform_bounds_loose(const float *m, double x, double y, double w,
                                   double h, int out[4]) {
  static const double corner[4][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
  double left = 1e18, top = 1e18, right = -1e18, bottom = -1e18;
  for (int i = 0; i < 4; i++) {
    double bx = x + corner[i][0] * w, by = y + corner[i][1] * h;
    double px = m[0] * bx + m[2] * by + m[4];
    double py = m[1] * bx + m[3] * by + m[5];
    if (px < left) {
      left = px;
    }
    if (py < top) {
      top = py;
    }
    if (px > right) {
      right = px;
    }
    if (py > bottom) {
      bottom = py;
    }
  }
  out[0] = (int)floor(left);
  out[1] = (int)floor(top);
  out[2] = (int)ceil(right);
  out[3] = (int)ceil(bottom);
}

static void set_rect(int *x, int *y, int *w, int *h, const int mapped[4]) {
  *x = mapped[0];
  *y = mapped[1];
  *w = mapped[2] - mapped[0];
  *h = mapped[3] - mapped[1];
}

/* A shape survives the transform when it stays the same kind of shape;
 * otherwise its bounds fold into the axis-aligned clip. */
static void transform_shape(AppShape *shape, const float *m, AppClip *clip,
                            int has_clip) {
  int mapped[4];
  float uniform_x = hypotf(m[0], m[1]), uniform_y = hypotf(m[2], m[3]);
  int uniform = fabsf(uniform_x - uniform_y) <= 1e-4f;
  if (transform_rect_exact(m, shape->x, shape->y, shape->w, shape->h, mapped) &&
      (shape->kind == APP_SHAPE_ROUND || uniform)) {
    set_rect(&shape->x, &shape->y, &shape->w, &shape->h, mapped);
    if (shape->radius > 0) {
      shape->radius = (int)(shape->radius * (uniform_x + uniform_y) / 2 + 0.5f);
    }
    return;
  }
  shape->kind = APP_SHAPE_NONE;
  int loose[4];
  transform_bounds_loose(m, shape->x, shape->y, shape->w, shape->h, loose);
  if (has_clip) {
    *clip = app_clip_intersect(
        *clip, (AppClip){loose[0], loose[1], loose[2] - loose[0], loose[3] - loose[1]});
  }
}

static int transform_paint(Bundle *b, AppPaint *p, const float *m) {
  if (p->kind >= PaintBackdrop) {
    return 1;
  }
  double x = 0, y = 0, w = 0, h = 0;
  if (p->kind == PaintRect) {
    const AppRect *r = &b->scene.rect[p->index];
    x = r->x;
    y = r->y;
    w = r->w;
    h = r->h;
  } else if (p->kind == PaintText) {
    const AppText *t = &b->scene.text[p->index];
    x = t->x;
    y = t->y;
  } else if (p->kind == PaintButton) {
    const AppButton *btn = &b->scene.button[p->index];
    x = btn->x;
    y = btn->y;
    w = btn->w;
    h = btn->h;
  } else if (p->kind == PaintImage) {
    const AppImage *image = &b->scene.image[p->index];
    x = image->x;
    y = image->y;
    w = image->w;
    h = image->h;
  }
  int mapped[4], clip_mapped[4];
  int exact = transform_rect_exact(m, x, y, w, h, mapped);
  int clip_exact =
      !p->clipped ||
      transform_rect_exact(m, p->clip.x, p->clip.y, p->clip.w, p->clip.h, clip_mapped);
  if (p->kind == PaintText) {
    const AppText *t = &b->scene.text[p->index];
    if (t->clip_w > 0 && !transform_rect_exact(m, t->clip_x, t->clip_y, t->clip_w,
                                               t->clip_h, clip_mapped)) {
      exact = 0;
    }
  }
  if (!exact || !clip_exact) {
    return 0;
  }
  if (p->kind == PaintRect) {
    AppRect *r = &b->scene.rect[p->index];
    set_rect(&r->x, &r->y, &r->w, &r->h, mapped);
  } else if (p->kind == PaintText) {
    AppText *t = &b->scene.text[p->index];
    t->x = mapped[0];
    t->y = mapped[1];
    if (t->clip_w > 0) {
      set_rect(&t->clip_x, &t->clip_y, &t->clip_w, &t->clip_h, clip_mapped);
    }
  } else if (p->kind == PaintButton) {
    AppButton *btn = &b->scene.button[p->index];
    set_rect(&btn->x, &btn->y, &btn->w, &btn->h, mapped);
  } else if (p->kind == PaintImage) {
    AppImage *image = &b->scene.image[p->index];
    set_rect(&image->x, &image->y, &image->w, &image->h, mapped);
    if (image->radius > 0) {
      float scale = (hypotf(m[0], m[1]) + hypotf(m[2], m[3])) / 2;
      image->radius = (int)(image->radius * scale + 0.5f);
    }
  }
  if (p->clipped) {
    set_rect(&p->clip.x, &p->clip.y, &p->clip.w, &p->clip.h, clip_mapped);
  }
  if (p->shape_count) {
    transform_shape(&p->shape, m, &p->clip, p->clipped);
  }
  return 1;
}

static void transform_nodes(Bundle *b, int index, const float *m) {
  Node *n = &b->node[index];
  int mapped[4];
  if (transform_rect_exact(m, n->x, n->y, n->w, n->h, mapped)) {
    set_rect(&n->x, &n->y, &n->w, &n->h, mapped);
  }
  if (n->clipped &&
      transform_rect_exact(m, n->clip.x, n->clip.y, n->clip.w, n->clip.h, mapped)) {
    set_rect(&n->clip.x, &n->clip.y, &n->clip.w, &n->clip.h, mapped);
  }
  if (n->shape_count) {
    transform_shape(&n->shape, m, &n->clip, n->clipped);
  }
  for (int i = 0; i < n->nkids; i++) {
    transform_nodes(b, n->kids[i], m);
  }
}

void ui_shape_propagate(Bundle *b, int index, const AppShape *shape) {
  Node *n = &b->node[index];
  for (int i = 0; i < n->nkids; i++) {
    Node *child = &b->node[n->kids[i]];
    if (!child->shape_count) {
      child->shape = *shape;
      child->shape_count = 1;
      ui_shape_propagate(b, n->kids[i], shape);
    }
  }
}

void ui_layout_clip_path(Bundle *b, int index, int first_paint, int end_paint,
                         LayoutMark all_from) {
  Node *n = &b->node[index];
  const Style *style = &b->style[n->style_id];
  if (style->clip_shape != APP_SHAPE_CIRCLE) {
    return;
  }
  double cx = n->x + shape_axis(style->clip_center_x_mode, style->clip_center_x, n->w);
  double cy = n->y + shape_axis(style->clip_center_y_mode, style->clip_center_y, n->h);
  double radius = style->clip_radius_mode == 2
                      ? sqrt(n->w * (double)n->w + n->h * (double)n->h) *
                            style->clip_radius / 100.0 / sqrt(2.0)
                      : style->clip_radius;
  if (!(radius > 0)) {
    /* A circle without area clips the whole element away. */
    layout_scene_restore(b, all_from);
    return;
  }
  int left = (int)floor(cx - radius), top = (int)floor(cy - radius);
  int right = (int)ceil(cx + radius), bottom = (int)ceil(cy + radius);
  AppShape shape = {.kind = APP_SHAPE_CIRCLE,
                    .x = left,
                    .y = top,
                    .w = right - left,
                    .h = bottom - top};
  for (int at = first_paint; at < end_paint; at++) {
    AppPaint *p = &b->scene.paint[at];
    if (p->kind >= PaintBackdrop || p->shape_count) {
      continue;
    }
    p->shape = shape;
    p->shape_count = 1;
  }
  if (!n->shape_count) {
    n->shape = shape;
    n->shape_count = 1;
  }
  ui_shape_propagate(b, index, &n->shape);
}

void ui_layout_transform(Bundle *b, int index, int first_paint, int end_paint) {
  Node *n = &b->node[index];
  const Style *style = &b->style[n->style_id];
  if (!style->transform_set) {
    return;
  }
  float m[6];
  memcpy(m, style->transform, sizeof m);
  m[4] += (float)(style->translate_percent[0] * n->w / 100.0f);
  m[5] += (float)(style->translate_percent[1] * n->h / 100.0f);
  /* Paint coordinates are absolute, so the origin joins them in scene
   * space: the origin point maps back onto itself. */
  double ox = n->x + shape_axis(style->origin_x_mode, style->origin_x, n->w);
  double oy = n->y + shape_axis(style->origin_y_mode, style->origin_y, n->h);
  m[4] = (float)(m[4] + ox - (m[0] * ox + m[2] * oy));
  m[5] = (float)(m[5] + oy - (m[1] * ox + m[3] * oy));
  for (int at = first_paint; at < end_paint; at++) {
    transform_paint(b, &b->scene.paint[at], m);
  }
  transform_nodes(b, index, m);
}
