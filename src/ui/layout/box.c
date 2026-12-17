#include "internal.h"
#include "../tree.h"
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
  if ((style->flags & STYLE_DISPLAY) && style->display >= STYLE_DISPLAY_TABLE) {
    return style->display == STYLE_DISPLAY_TABLE_ROW    ? ELEM_ROW
           : style->display == STYLE_DISPLAY_TABLE_CELL ? ELEM_CELL
                                                        : ELEM_BLOCK;
  }
  int flex_item =
      parent && (parent->flags & STYLE_DISPLAY) &&
      (parent->display == STYLE_DISPLAY_FLEX || parent->display == STYLE_DISPLAY_GRID);
  if (kind == ELEM_INLINE &&
      (flex_item || layout_out_of_flow(style) ||
       ((style->flags & STYLE_DISPLAY) && (style->display == STYLE_DISPLAY_BLOCK ||
                                           style->display == STYLE_DISPLAY_LIST_ITEM ||
                                           style->display == STYLE_DISPLAY_FLEX ||
                                           style->display == STYLE_DISPLAY_GRID)))) {
    return ELEM_BLOCK;
  }
  return kind;
}

void layout_elem_defaults(int tag, int *margin, int *padding, int *size) {
  const UiElement *defaults = element(tag);
  *margin = defaults->margin;
  *padding = defaults->padding;
  *size = defaults->size;
}

int layout_limit_height(const Style *s, int height) {
  if ((s->flags & STYLE_MAX_HEIGHT) && height > s->max_height) {
    height = s->max_height;
  }
  if ((s->flags & STYLE_MIN_HEIGHT) && height < s->min_height) {
    height = s->min_height;
  }
  return height;
}

static int width_limit(const Style *st, int mode, int value, int available) {
  if (mode == STYLE_PERCENT) {
    return available * value / 100;
  }
  if (mode == STYLE_CH) {
    /* Use a run to preserve fractional zero advances. The style stores tenths of ch. */
    int zeros = platform_text_width(st->font, st->size ? st->size : 16, st->weight,
                                    st->italic, 0, "0000000000");
    return (zeros * value + 50) / 100;
  }
  return value;
}

int layout_limit_width(const Style *st, int width, int available) {
  if (st->flags & STYLE_MAX_WIDTH) {
    int maximum = width_limit(st, st->max_width_mode, st->max_width, available);
    if (width > maximum) {
      width = maximum;
    }
  }
  if (st->flags & STYLE_MIN_WIDTH) {
    int minimum = width_limit(st, st->min_width_mode, st->min_width, available);
    if (width < minimum) {
      width = minimum;
    }
  }
  return width;
}

int layout_resolve_width(const Style *st, int avail, int margins) {
  int width = avail - margins;
  if ((st->flags & STYLE_WIDTH) && st->width_mode == STYLE_PX) {
    width = st->width;
  } else if ((st->flags & STYLE_WIDTH) && st->width_mode == STYLE_PERCENT) {
    width = avail * st->width / 100;
  } else if ((st->flags & STYLE_WIDTH) && st->width_mode == STYLE_CALC &&
             st->width_expression) {
    width = css_width_pixels(st->width_expression, avail);
  }
  return layout_limit_width(st, width, avail);
}

int layout_resolve_height(const Style *st) {
  if (!(st->flags & STYLE_HEIGHT)) {
    return 0;
  }
  if (st->height_mode == STYLE_PERCENT) {
    return 0;
  }
  if (st->height_mode == STYLE_PX) {
    return st->height;
  }
  return 0;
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
