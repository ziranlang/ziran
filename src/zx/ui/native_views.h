#ifndef ZX_UI_NATIVE_VIEWS_H
#define ZX_UI_NATIVE_VIEWS_H

#include "internal.h"
#include "../../ui/css/border.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* An element with a nativeView property reserves its box for a view of the operating
 * system. The window shows that view above the scene, so it needs the element's place,
 * what clips it, and the dialogs and popovers that paint over it. */

static const char *native_view_name(const Bundle *b, int index) {
  const SemAttr *a = ui_node_attribute(&b->node[index], SEM_NATIVE_VIEW);
  return a && a->type == SEM_STRING && a->str && *a->str ? a->str : NULL;
}

/* The next element with a native view after INDEX, or -1. Start with -1. */
static int native_view_next(const Bundle *b, int index) {
  while (++index < b->nnode) {
    if (b->node[index].nsem && native_view_name(b, index)) {
      return index;
    }
  }
  return -1;
}

/* The box of an element, its corner radii and its transform into the window. */
static int native_view_shape(const Bundle *b, int index, char *out, size_t size) {
  const Node *node = &b->node[index];
  const Style *style = &b->style[node->style_id];
  CssBorderPaint border;
  css_border_prepare(style, node->w, node->h, style->color, &border);
  float m[6];
  ui_node_window_transform(b, index, m);
  const float *r = border.radius;
  return snprintf(out, size,
                  "%d,%d,%d,%d,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,"
                  "%.9g,%.9g,%.9g,%.9g,%.9g,%.9g",
                  node->x, node->y, node->w, node->h, r[0], r[1], r[2], r[3], r[4],
                  r[5], r[6], r[7], m[0], m[2], m[4], m[1], m[3], m[5]);
}

/* What the clips around an element leave of it, in window pixels. */
static AppClip native_view_clip(const Bundle *b, int index) {
  const Node *n = &b->node[index];
  AppClip box = {n->x, n->y, n->w, n->h};
  if (n->clipped && !n->transformed) {
    box = app_clip_intersect(box, n->clip);
  }
  for (int at = index; at >= 0; at = b->node[at].parent) {
    n = &b->node[at];
    if (n->transformed) {
      box = app_transform_extent(n->transform, box, 0);
      if (n->clipped) {
        box = app_clip_intersect(box, n->clip);
      }
    }
  }
  return app_clip_intersect(box, (AppClip){0, 0, b->scene.w, b->scene.h});
}

static double native_view_opacity(const Bundle *b, int index) {
  double opacity = 1;
  for (int at = index; at >= 0; at = b->node[at].parent) {
    const Style *style = &b->style[b->node[at].style_id];
    opacity *= style->opacity_set ? style->opacity : 1;
  }
  return opacity;
}

/* The place, then the visible part, the opacity and whether touches reach the element.
 * An element without a place keeps its view, which is hidden meanwhile. */
static void native_view_place(const Bundle *b, int index, char *out, size_t size) {
  AppClip clip = {0};
  if (ui_node_rendered(b, index) && !b->style[b->node[index].style_id].visibility) {
    clip = native_view_clip(b, index);
  }
  int used = native_view_shape(b, index, out, size);
  snprintf(out + used, size - (size_t)used, ",%d,%d,%d,%d,%.4g,%d", clip.x, clip.y,
           clip.w > 0 ? clip.w : 0, clip.h > 0 ? clip.h : 0,
           native_view_opacity(b, index), ui_dialog_pointer_allows(b, index) != 0);
}

/* The paint order of the dialog or popover that holds an element: dialogs follow the
 * page, and popovers follow all dialogs. */
static size_t native_view_layer(const Bundle *b, int index) {
  for (int at = index; at >= 0; at = b->node[at].parent) {
    for (size_t i = 0; i < zx_ui.popovers.count; i++) {
      if (zx_ui.popovers.layers[i].node == at) {
        return zx_ui.dialogs.count + i + 1;
      }
    }
    for (size_t i = 0; i < zx_ui.dialogs.count; i++) {
      if (zx_ui.dialogs.layers[i].laid_out &&
          ui_node_find(b, zx_ui.dialogs.layers[i].id) == at) {
        return i + 1;
      }
    }
  }
  return 0;
}

/* The element of the paint layer LAYER, counted from one, or -1. */
static int native_view_layer_node(const Bundle *b, size_t layer) {
  if (layer <= zx_ui.dialogs.count) {
    const DialogLayer *dialog = &zx_ui.dialogs.layers[layer - 1];
    return dialog->laid_out ? ui_node_find(b, dialog->id) : -1;
  }
  int node = zx_ui.popovers.layers[layer - zx_ui.dialogs.count - 1].node;
  return node >= 0 && node < b->nnode ? node : -1;
}

/* The layers above an element, from the lowest: the RGBA color of a backdrop or 0,
 * then the shape. Semicolons separate them. The caller frees the text. */
static char *native_view_cover(const Bundle *b, int index) {
  enum { SHAPE = 336 };

  size_t layers = zx_ui.dialogs.count + zx_ui.popovers.count;
  size_t first = native_view_layer(b, index), used = 0;
  char *out = malloc((layers - first) * SHAPE + 1);
  if (!out) {
    zx_error("out of memory");
  }
  *out = 0;
  for (size_t layer = first + 1; layer <= layers; layer++) {
    int node = native_view_layer_node(b, layer);
    if (node < 0) {
      continue;
    }
    unsigned backdrop =
        layer <= zx_ui.dialogs.count ? b->node[node].dialog_backdrop : 0;
    used += (size_t)snprintf(out + used, SHAPE, "%s%u,", used ? ";" : "", backdrop);
    used += (size_t)native_view_shape(b, node, out + used, SHAPE - 16);
  }
  return out;
}

#endif
