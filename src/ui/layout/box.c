#include "internal.h"
#include "../tree.h"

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
  int flex_item =
      parent && (parent->flags & STYLE_DISPLAY) &&
      (parent->display == STYLE_DISPLAY_FLEX || parent->display == STYLE_DISPLAY_GRID);
  if (kind == ELEM_INLINE && (flex_item || ((style->flags & STYLE_DISPLAY) &&
                                            (style->display == STYLE_DISPLAY_BLOCK ||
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

int layout_limit_width(const Style *st, int width, int available) {
  if (st->flags & STYLE_MAX_WIDTH) {
    int maximum = st->max_width_mode == STYLE_PERCENT ? available * st->max_width / 100
                                                      : st->max_width;
    if (width > maximum) {
      width = maximum;
    }
  }
  if (st->flags & STYLE_MIN_WIDTH) {
    int minimum = st->min_width_mode == STYLE_PERCENT ? available * st->min_width / 100
                                                      : st->min_width;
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
