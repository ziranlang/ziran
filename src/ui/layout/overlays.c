#include "internal.h"

int bundle_layout_overlay(Bundle *b, int index, int *scroll, int document_scroll,
                          int focus) {
  Node *n = &b->node[index];
  Style *style = &b->style[n->style_id], saved = *style;
  int dm, dp, ds;
  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  int edges_x = layout_box_edges_x(style, dp, 1);
  int edges_y = layout_box_edges_y(style, dp, 1);
  int available = style->flags & STYLE_MAX_WIDTH
                      ? layout_limit_width(style, b->scene.w, b->scene.w, edges_x)
                  : b->scene.w > 32 ? b->scene.w - 32
                                    : 1;
  if (available > b->scene.w) {
    available = b->scene.w;
  }
  int vertical = style->flags & STYLE_MAX_HEIGHT ? style->max_height + edges_y
                 : b->scene.h > 32               ? b->scene.h - 32
                                                 : 1;
  if (vertical > b->scene.h) {
    vertical = b->scene.h;
  }
  int edge = (b->scene.h - vertical) / 2;
  int width = layout_resolve_width(style, available, 0, edges_x);
  if (width > available) {
    width = available;
  }
  style->flags |= STYLE_WIDTH;
  style->width_mode = STYLE_BORDER_PX;
  style->width = width;
  b->overlay_root = index + 1;
  layout_clear_clips(b, index);
  LayoutMark mark = layout_scene_mark(b);
  layout_node(b, index, 0, 0, available, layout_page_text(style), 14, 0, 0, 0);
  if (focus >= 0 && layout_scroll_reveal(b, focus)) {
    layout_scene_restore(b, mark);
    layout_clear_clips(b, index);
    layout_node(b, index, 0, 0, available, layout_page_text(style), 14, 0, 0, 0);
  }
  int maximum = n->h > vertical ? n->h - vertical : 0;
  int top = maximum ? edge : (b->scene.h - n->h) / 2;
  if (focus >= 0 && maximum) {
    Node *control = &b->node[focus];
    if (control->y + top - *scroll < edge) {
      *scroll = control->y + top - edge;
    }
    if (control->y + control->h + top - *scroll > b->scene.h - edge) {
      *scroll = control->y + control->h + top - b->scene.h + edge;
    }
  }
  if (*scroll < 0) {
    *scroll = 0;
  }
  if (*scroll > maximum) {
    *scroll = maximum;
  }
  int dx = (b->scene.w - n->w) / 2 - n->x;
  int dy = top - n->y - *scroll + document_scroll;
  layout_scene_shift(b, mark, layout_scene_mark(b), dx, dy);
  layout_shift_nodes(b, index, dx, dy);
  *style = saved;
  b->overlay_root = 0;
  return maximum;
}

int bundle_layout_popover(Bundle *b, int index, int anchor, int *scroll,
                          int document_scroll, int focus) {
  Node *n = &b->node[index], *a = anchor >= 0 ? &b->node[anchor] : NULL;
  if (!n->popover_point && (!a || a->w <= 0 || a->h <= 0)) {
    return 0;
  }
  Style *style = &b->style[n->style_id], saved = *style;
  int margin = b->scene.w > 16 ? 8 : 0, available = b->scene.w - margin * 2;
  if (available < 1) {
    available = 1;
  }
  int dm, dp, ds;
  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  int edges_x = layout_box_edges_x(style, dp, 1);
  int width = layout_resolve_width(style, available, 0, edges_x);
  if (width > available) {
    width = available;
  }
  style->flags |= STYLE_WIDTH;
  style->width_mode = STYLE_BORDER_PX;
  style->width = width;
  b->overlay_root = index + 1;
  layout_clear_clips(b, index);
  LayoutMark mark = layout_scene_mark(b);
  layout_node(b, index, 0, 0, available, layout_page_text(style), 14, 0, 0, 0);
  if (focus >= 0 && layout_scroll_reveal(b, focus)) {
    layout_scene_restore(b, mark);
    layout_clear_clips(b, index);
    layout_node(b, index, 0, 0, available, layout_page_text(style), 14, 0, 0, 0);
  }
  int above = a ? a->y - document_scroll - 4 : 0,
      below = a ? b->scene.h - (a->y - document_scroll + a->h + 4) : 0;
  int up = n->popover_above;
  if (n->h > (up ? above : below) && (up ? below : above) > (up ? above : below)) {
    up = !up;
  }
  int top = n->popover_point ? n->popover_y
            : up             ? a->y - document_scroll - 4 - n->h
                             : a->y - document_scroll + a->h + 4;
  int maximum = n->h > b->scene.h ? n->h - b->scene.h : 0;
  if (!n->popover_point) {
    if (top + n->h > b->scene.h) {
      top = b->scene.h - n->h;
    }
    if (top < 0) {
      top = 0;
    }
  }
  if (focus >= 0 && maximum) {
    Node *control = &b->node[focus];
    if (control->y - *scroll < 0) {
      *scroll = control->y;
    }
    if (control->y + control->h - *scroll > b->scene.h) {
      *scroll = control->y + control->h - b->scene.h;
    }
  }
  if (*scroll < 0) {
    *scroll = 0;
  }
  if (*scroll > maximum) {
    *scroll = maximum;
  }
  int left = n->popover_point ? n->popover_x
             : n->popover_end ? a->x + a->w - n->w
                              : a->x;
  if (!n->popover_point) {
    if (left + n->w > b->scene.w - margin) {
      left = b->scene.w - margin - n->w;
    }
    if (left < margin) {
      left = margin;
    }
  }
  int dx = left - n->x, dy = top - n->y - *scroll + document_scroll;
  layout_scene_shift(b, mark, layout_scene_mark(b), dx, dy);
  layout_shift_nodes(b, index, dx, dy);
  *style = saved;
  b->overlay_root = 0;
  return maximum;
}
