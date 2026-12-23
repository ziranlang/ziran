#include "internal.h"
#include <math.h>
#include "../tree.h"
#include "../css/border.h"
#include "../css/css.h"

static const UiElement *element(int tag) {
  if (!bundle_tag_valid(tag)) {
    bundle_fatal("invalid element tag %d", tag);
  }
  return &ui_elements[tag];
}

int layout_node_kind(const Bundle *b, const Node *node) {
  int kind = element(node->tag)->kind;
  const Style *style = &b->style[node->style_id];
  const Style *parent =
      node->parent >= 0 ? &b->style[b->node[node->parent].style_id] : NULL;
  if (node->select_rows || node->select_listed) {
    return ELEM_BLOCK;
  }
  if (layout_line_break(node)) {
    return ELEM_INLINE;
  }
  const int display =
      (style->flags & STYLE_DISPLAY) ? style->display : STYLE_DISPLAY_DEFAULT;
  if (display >= STYLE_DISPLAY_TABLE && display != STYLE_DISPLAY_INLINE) {
    return display == STYLE_DISPLAY_TABLE_ROW    ? ELEM_ROW
           : display == STYLE_DISPLAY_TABLE_CELL ? ELEM_CELL
                                                 : ELEM_BLOCK;
  }
  int flex_item =
      parent && (parent->flags & STYLE_DISPLAY) &&
      (parent->display == STYLE_DISPLAY_FLEX || parent->display == STYLE_DISPLAY_GRID);
  if (kind == ELEM_INLINE ||
      (display == STYLE_DISPLAY_INLINE &&
       (kind == ELEM_BLOCK || kind == ELEM_ROW || kind == ELEM_CELL))) {
    /* It is a box of its own unless the builder made it a part of its parent's text. */
    const int box =
        flex_item || layout_out_of_flow(style) || node->inline_object ||
        (display != STYLE_DISPLAY_DEFAULT && display != STYLE_DISPLAY_INLINE) ||
        !node->inline_offset;
    return box && display != STYLE_DISPLAY_NONE ? ELEM_BLOCK : ELEM_INLINE;
  }
  /* A rule with a look of its own is an empty box. */
  if (kind == ELEM_HR && (style->border_css.style_set ||
                          (style->flags & (STYLE_BORDER | STYLE_HEIGHT | STYLE_BG)))) {
    return ELEM_BLOCK;
  }
  return kind;
}

void layout_elem_defaults(int tag, int *margin, int *padding, float *size) {
  const UiElement *defaults = element(tag);
  *margin = defaults->margin;
  *padding = defaults->padding;
  *size = defaults->size;
}

int layout_box_edges_x(const Style *st, int default_padding, int include_border) {
  if (st->box_sizing == BOX_SIZING_BORDER) {
    return 0;
  }
  int left = (st->flags & STYLE_PADDING) ? (st->padding[3] > 0 ? st->padding[3] : 0)
                                         : default_padding;
  int right = (st->flags & STYLE_PADDING) ? (st->padding[1] > 0 ? st->padding[1] : 0)
                                          : default_padding;
  int has_border =
      st->edge_width_set || st->border_css.style_set || (st->flags & STYLE_BORDER);
  if (has_border && include_border) {
    int border = css_border_width(st, 3) + css_border_width(st, 1);
    if (st->html && !(st->flags & STYLE_PADDING)) {
      return border;
    }
    return left + right + border;
  }
  return left + right;
}

int layout_box_edges_y(const Style *st, int default_padding, int include_border) {
  if (st->box_sizing == BOX_SIZING_BORDER) {
    return 0;
  }
  int top = (st->flags & STYLE_PADDING) ? (st->padding[0] > 0 ? st->padding[0] : 0)
                                        : default_padding;
  int bottom = (st->flags & STYLE_PADDING) ? (st->padding[2] > 0 ? st->padding[2] : 0)
                                           : default_padding;
  int has_border =
      st->edge_width_set || st->border_css.style_set || (st->flags & STYLE_BORDER);
  if (has_border && include_border) {
    int border = css_border_width(st, 0) + css_border_width(st, 2);
    if (st->html && !(st->flags & STYLE_PADDING)) {
      return border;
    }
    return top + bottom + border;
  }
  return top + bottom;
}

int layout_limit_height(const Style *s, int height, int edges_y) {
  if ((s->flags & STYLE_MAX_HEIGHT) && height > s->max_height + edges_y) {
    height = s->max_height + edges_y;
  }
  if ((s->flags & STYLE_MIN_HEIGHT) && height < s->min_height + edges_y) {
    height = s->min_height + edges_y;
  }
  return height;
}

static int width_limit(const Style *st, int mode, int value, int available) {
  if (mode == STYLE_PERCENT) {
    return available * value / 100;
  }
  if (mode == STYLE_CH) {
    /* Use a run to preserve fractional zero advances. The style stores tenths of ch. */
    int zeros = st->text_size
                    ? platform_text_width(st->text_font, st->text_size, st->text_weight,
                                          st->text_italic, 0, "0000000000")
                    : platform_text_width(st->font, st->size ? st->size : 16,
                                          st->weight, st->italic, 0, "0000000000");
    return (zeros * value + 50) / 100;
  }
  return value;
}

int layout_limit_width(const Style *st, int width, int available, int edges_x) {
  if (st->flags & STYLE_MAX_WIDTH) {
    int maximum =
        width_limit(st, st->max_width_mode, st->max_width, available) + edges_x;
    if (width > maximum) {
      width = maximum;
    }
  }
  if (st->flags & STYLE_MIN_WIDTH) {
    int minimum =
        width_limit(st, st->min_width_mode, st->min_width, available) + edges_x;
    if (width < minimum) {
      width = minimum;
    }
  }
  return width;
}

int layout_resolve_width(const Style *st, int avail, int margins, int edges_x) {
  int width = avail - margins;
  if ((st->flags & STYLE_WIDTH) && st->width_mode == STYLE_BORDER_PX) {
    width = st->width;
  } else if ((st->flags & STYLE_WIDTH) && st->width_mode == STYLE_PX) {
    width = st->width + edges_x;
  } else if ((st->flags & STYLE_WIDTH) && st->width_mode == STYLE_PERCENT) {
    width = avail * st->width / 100 + edges_x;
  } else if ((st->flags & STYLE_WIDTH) && st->width_mode == STYLE_CALC &&
             st->width_expression) {
    width = css_width_pixels(st->width_expression, avail) + edges_x;
  }
  return layout_limit_width(st, width, avail, edges_x);
}

int layout_resolve_height(const Style *st, int edges_y) {
  if (!(st->flags & STYLE_HEIGHT)) {
    return 0;
  }
  if (st->height_mode == STYLE_BORDER_PX) {
    return st->height;
  }
  if (st->height_mode == STYLE_PERCENT) {
    return 0;
  }
  if (st->height_mode == STYLE_PX) {
    return st->height + edges_y;
  }
  return 0;
}

/* The width that aspect-ratio gives a box of known height, or -1. */
int layout_ratio_width(const Style *st, int padding) {
  int height = layout_resolve_height(st, layout_box_edges_y(st, padding, 0));
  if (!(st->aspect_ratio > 0) || height <= 0 ||
      ((st->flags & STYLE_WIDTH) && st->width_mode != STYLE_AUTO)) {
    return -1;
  }
  return (int)round((height - layout_box_edges_y(st, padding, 0)) * st->aspect_ratio) +
         layout_box_edges_x(st, padding, 0);
}

int layout_node_visible(Bundle *b, int idx) {
  Node *n = &b->node[idx];
  Style *st = &b->style[n->style_id];

  if ((n->dialog_open || n->popover_open) && b->overlay_root != idx + 1) {
    return 0;
  }

  if ((st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_NONE) {
    return 0;
  }
  return 1;
}

int layout_out_of_flow(const Style *st) {
  return st->position == POSITION_ABSOLUTE || st->position == POSITION_FIXED;
}

#include "list.h"
