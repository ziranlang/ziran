#include "internal.h"
#include <limits.h>

/* Where a dialog of SIZE stands along one axis, or -1 to centre it. START is the side
 * it is placed from: 0 for the top, 3 for the left. Browsers place dialogs between
 * insets of 0, with automatic margins that share the room that is left. */
static int dialog_place(const Style *style, int start, int extent, int size) {
  int end = start == 3 ? 1 : 2, from = layout_inset(style, start, extent),
      to = layout_inset(style, end, extent);
  if (from == INT_MIN && to == INT_MIN) {
    return -1;
  }
  from = from == INT_MIN ? 0 : from;
  if ((style->flags & STYLE_MARGIN) && !(style->margin_auto & (1 << start))) {
    return from + style->margin[start];
  }
  int room = extent - from - (to == INT_MIN ? 0 : to) - size;
  return from + (room > 0 ? room / 2 : 0);
}

int bundle_layout_overlay(Bundle *b, int index, int *scroll, int document_scroll,
                          int focus) {
  Node *n = &b->node[index];
  Style *style = &b->style[n->style_id], saved = *style;
  int dm, dp;
  float ds;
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
  const int fits = (style->flags & STYLE_WIDTH) && style->width_mode == STYLE_AUTO &&
                   style->width == STYLE_FIT_CONTENT;
  const int margins =
      style->flags & STYLE_MARGIN ? style->margin[1] + style->margin[3] : 2 * dm;
  int width =
      fits ? layout_fitted_width(b, index, available + margins, 14, 0, 0, 0) - margins
           : layout_resolve_width(style, available, 0, edges_x);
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
  /* The dialog is placed first and transformed from there. */
  int moved_x, moved_y;
  ui_layout_moved(b, index, &moved_x, &moved_y);
  int maximum = n->h > vertical ? n->h - vertical : 0;
  int left = dialog_place(style, 3, b->scene.w, n->w),
      top = maximum ? -1 : dialog_place(style, 0, b->scene.h, n->h);
  left = left < 0 ? (b->scene.w - n->w) / 2 : left;
  top = maximum ? edge : top < 0 ? (b->scene.h - n->h) / 2 : top;
  if (focus >= 0 && maximum) {
    const Node *control = &b->node[focus];
    int y = control->y - moved_y + top;
    if (y - *scroll < edge) {
      *scroll = y - edge;
    }
    if (y + control->h - *scroll > b->scene.h - edge) {
      *scroll = y + control->h - b->scene.h + edge;
    }
  }
  if (*scroll < 0) {
    *scroll = 0;
  }
  if (*scroll > maximum) {
    *scroll = maximum;
  }
  int dx = left - n->x + moved_x;
  int dy = top - n->y - *scroll + document_scroll + moved_y;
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
  int dm, dp;
  float ds;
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
  int moved_x, moved_y;
  ui_layout_moved(b, index, &moved_x, &moved_y);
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
    const Node *control = &b->node[focus];
    int y = control->y - moved_y;
    if (y - *scroll < 0) {
      *scroll = y;
    }
    if (y + control->h - *scroll > b->scene.h) {
      *scroll = y + control->h - b->scene.h;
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
  int dx = left - n->x + moved_x;
  int dy = top - n->y - *scroll + document_scroll + moved_y;
  layout_scene_shift(b, mark, layout_scene_mark(b), dx, dy);
  layout_shift_nodes(b, index, dx, dy);
  *style = saved;
  b->overlay_root = 0;
  return maximum;
}
