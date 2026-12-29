#include "internal.h"
#include "../tree.h"
#include "../css/border.h"
#include <math.h>
#include <string.h>

/* Paint-time CSS transforms and basic-shape clips. The cascade resolves a
 * transform list into one matrix and a circle into a center and radius.
 * A transform that moves an element by whole pixels shifts its finished
 * paint commands and boxes in place. Every other matrix turns the element's
 * commands into a transform group: they keep the element's own coordinates
 * and the renderers map them with antialiased edges. */

static double shape_axis(unsigned char mode, float value, float extent) {
  if (mode == 1) {
    return value;
  }
  if (mode == 2) {
    return extent * value / 100.0;
  }
  return extent / 2.0;
}

static int whole(double value) {
  return fabs(value) < (1 << 26) && value == nearbyint(value);
}

static int linear_identity(const float *m) {
  return m[0] == 1 && m[1] == 0 && m[2] == 0 && m[3] == 1;
}

int ui_layout_transform_reserve(const Bundle *b, int index) {
  const Style *style = &b->style[b->node[index].style_id];
  if (b->node[index].ahead) {
    return 1;
  }
  if (!style->transform_set) {
    return 0;
  }
  /* Only a percentage translation waits for the element's size to decide
   * whether it lands on whole pixels. */
  return !linear_identity(style->transform) || style->translate_percent[0] ||
         style->translate_percent[1] || style->translate_percent[2] ||
         style->translate_percent[3] || !whole(style->transform[4]) ||
         !whole(style->transform[5]);
}

int layout_group_end(const Bundle *b, int open) {
  int depth = 0;
  for (int at = open; at < b->scene.npaint; at++) {
    const AppPaint *p = &b->scene.paint[at];
    if (app_transform_group(p)) {
      depth++;
    } else if (p->kind == PaintTransformEnd && !--depth) {
      return at;
    }
  }
  bundle_fatal("transform group has no end");
  return b->scene.npaint;
}

void ui_shape_propagate(Bundle *b, int index, const AppShape *shape) {
  Node *n = &b->node[index];
  for (int i = 0; i < n->nkids; i++) {
    Node *child = &b->node[n->kids[i]];
    if (child->transformed) {
      if (!child->outer_shape_count) {
        child->outer_shape = *shape;
        child->outer_shape_count = 1;
      }
    } else if (!child->shape_count) {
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
  AppClip rect;
  if (ui_node_clip_rect(n, style, &rect)) {
    for (int at = first_paint; at < end_paint; at++) {
      AppPaint *p = &b->scene.paint[at];
      p->clip = p->clipped ? app_clip_intersect(p->clip, rect) : rect;
      p->clipped = 1;
      if (app_transform_group(p)) {
        at = layout_group_end(b, at);
      }
    }
  }
  if (style->clip_path.kind != CSS_CLIP_CIRCLE) {
    return;
  }
  double cx = n->x + shape_axis(style->clip_path.data.circle.center_x_mode,
                                style->clip_path.data.circle.center_x, n->w);
  double cy = n->y + shape_axis(style->clip_path.data.circle.center_y_mode,
                                style->clip_path.data.circle.center_y, n->h);
  double radius = style->clip_path.data.circle.radius_mode == 2
                      ? sqrt(n->w * (double)n->w + n->h * (double)n->h) *
                            style->clip_path.data.circle.radius / 100.0 / sqrt(2.0)
                      : style->clip_path.data.circle.radius;
  if (!(radius > 0)) {
    /* A circle without area excludes both pixels and pointer events. */
    n->shape = (AppShape){.kind = APP_SHAPE_CIRCLE};
    n->shape_count = 1;
    ui_shape_propagate(b, index, &n->shape);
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
    if (app_transform_group(p)) {
      if (!p->shape_count) {
        p->shape = shape;
        p->shape_count = 1;
      }
      at = layout_group_end(b, at);
      continue;
    }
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

/* CSS Transforms 1 §6. For CSS layout boxes fill-box uses the content
 * edges. Stroke-box and view-box both use the outer border edges. */
static AppClip reference_box(const Node *n, const Style *style, int box) {
  AppClip rect = {n->x, n->y, n->w, n->h};
  if (box == CSS_BOX_CONTENT || box == CSS_BOX_FILL) {
    int edge[4];
    for (int i = 0; i < 4; i++) {
      edge[i] = css_border_width(style, i);
      if ((style->flags & STYLE_PADDING) && style->padding[i] > 0) {
        edge[i] += style->padding[i];
      }
    }
    rect.x += edge[3];
    rect.y += edge[0];
    rect.w -= edge[3] + edge[1];
    rect.h -= edge[0] + edge[2];
    if (rect.w < 0) {
      rect.w = 0;
    }
    if (rect.h < 0) {
      rect.h = 0;
    }
  }
  return rect;
}

void ui_layout_transform_at(const Bundle *b, int index, const float transform[6],
                            const float percent[4], float m[6]) {
  const Node *n = &b->node[index];
  const Style *style = &b->style[n->style_id];
  AppClip ref = reference_box(n, style, style->transform_box);
  memcpy(m, transform, 6 * sizeof *m);
  m[4] += (percent[0] * ref.w + percent[2] * ref.h) / 100.0f;
  m[5] += (percent[1] * ref.w + percent[3] * ref.h) / 100.0f;
  /* Paint coordinates are absolute, so the origin joins them in scene
   * space: the origin point maps back onto itself. */
  double ox = ref.x + shape_axis(style->origin_x_mode, style->origin_x, ref.w);
  double oy = ref.y + shape_axis(style->origin_y_mode, style->origin_y, ref.h);
  m[4] = (float)(m[4] + ox - (m[0] * ox + m[2] * oy));
  m[5] = (float)(m[5] + oy - (m[1] * ox + m[3] * oy));
  for (int i = 0; i < 6; i++) {
    if (!isfinite(m[i])) {
      bundle_fatal("CSS transform exceeds finite coordinates");
    }
  }
}

static void scene_matrix(const Bundle *b, int index, float m[6]) {
  static const float none[6] = {1, 0, 0, 1, 0, 0}, still[4] = {0};
  const Style *style = &b->style[b->node[index].style_id];
  ui_layout_transform_at(b, index, style->transform_set ? style->transform : none,
                         style->transform_set ? style->translate_percent : still, m);
}

int ui_layout_repaint_group(Bundle *b, int index, int was_faded) {
  Node *n = &b->node[index];
  const Style *style = &b->style[n->style_id];
  if (!n->transformed || !ui_layout_transform_reserve(b, index)) {
    return 0;
  }
  float m[6];
  scene_matrix(b, index, m);
  if (!n->ahead && linear_identity(m) && whole(m[4]) && whole(m[5])) {
    return 0;
  }
  int at = -1;
  for (int i = 0; i < b->scene.npaint; i++) {
    const AppPaint *p = &b->scene.paint[i];
    if (p->kind == PaintTransformBegin && p->index == index + 1 &&
        !memcmp(p->transform, n->transform, sizeof p->transform)) {
      if (at >= 0) {
        return 0;
      }
      at = i;
    }
  }
  if (at < 0) {
    return 0;
  }
  AppPaint *inner = &b->scene.paint[at + 1];
  int faded = style->opacity_set && (style->opacity < 1 || n->ahead);
  if (was_faded != faded || (faded && inner->kind != PaintOpacityBegin)) {
    return 0;
  }
  if (faded) {
    inner->index = (int)(style->opacity * 65535 + 0.5f);
  }
  memcpy(b->scene.paint[at].transform, m, sizeof m);
  memcpy(n->transform, m, sizeof m);
  return 1;
}

/* How far its transform moved an element that was shifted in place. */
void ui_layout_moved(const Bundle *b, int index, int *dx, int *dy) {
  const Node *n = &b->node[index];
  *dx = *dy = 0;
  if (!n->transformed && b->style[n->style_id].transform_set) {
    float m[6];
    scene_matrix(b, index, m);
    *dx = (int)nearbyint(m[4]);
    *dy = (int)nearbyint(m[5]);
  }
}

void ui_layout_transform(Bundle *b, int index, int reserved, LayoutMark from) {
  Node *n = &b->node[index];
  const Style *style = &b->style[n->style_id];
  if (!style->transform_set && !n->ahead) {
    return;
  }
  float m[6];
  scene_matrix(b, index, m);
  if (!n->ahead && linear_identity(m) && whole(m[4]) && whole(m[5])) {
    int dx = (int)nearbyint(m[4]), dy = (int)nearbyint(m[5]);
    if (dx || dy) {
      layout_scene_shift(b, from, layout_scene_mark(b), dx, dy);
      layout_shift_nodes(b, index, dx, dy);
    }
    return;
  }
  n->transformed = 1;
  memcpy(n->transform, m, sizeof m);
  /* An element that painted nothing still hit-tests through its matrix. */
  if (reserved >= 0) {
    AppPaint *open = &b->scene.paint[reserved];
    open->index = index + 1;
    memcpy(open->transform, m, sizeof m);
    layout_paint(b, PaintTransformEnd, 1);
  }
}
