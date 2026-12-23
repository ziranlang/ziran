/* The margins of blocks in a page join as in a browser: the space between two blocks is
 * the larger margin, not both, and the margins of the first and last block in another
 * lie outside it. Included by node.c. A window of components has no such rule. */

typedef struct {
  int above, below; /* the largest margin and the most negative one */
} Margins;

static Margins margins_join(Margins a, Margins b) {
  return (Margins){a.above > b.above ? a.above : b.above,
                   a.below < b.below ? a.below : b.below};
}

static Margins own_margin(const Bundle *b, int index, int side) {
  const Node *n = &b->node[index];
  const Style *style = &b->style[n->style_id];
  int margin, padding;
  float size;
  layout_elem_defaults(n->tag, &margin, &padding, &size);
  if (style->flags & STYLE_MARGIN) {
    margin = style->margin[side];
  }
  return (Margins){margin > 0 ? margin : 0, margin < 0 ? margin : 0};
}

/* Whether the text of NODE from START to END makes a line. */
static int has_line(const Bundle *b, const Node *n, size_t start, size_t end) {
  int kept = b->style[n->style_id].white_space;
  if (kept == WHITE_SPACE_PRE || kept == WHITE_SPACE_PRE_WRAP) {
    return start < end;
  }
  while (start < end && strchr(" \t\r\n\f", n->text[start])) {
    start++;
  }
  return start < end;
}

/* Whether a block at SIDE of NODE, 0 at its top and 2 at its bottom, has its margin
 * outside NODE. */
static int margin_passes(Bundle *b, int index, int side) {
  const Node *n = &b->node[index];
  const Style *style = &b->style[n->style_id];
  int margin, padding;
  float size;
  if (n->parent < 0 || layout_node_kind(b, n) != ELEM_BLOCK || n->inline_object ||
      style->flow_root || style->old_box || n->scroll || n->select_rows ||
      n->select_label_length || n->tag == UI_TAG_fieldset || n->tag == UI_TAG_table ||
      layout_out_of_flow(style) || style->overflow_x != OVERFLOW_VISIBLE ||
      style->overflow_y != OVERFLOW_VISIBLE ||
      ((style->flags & STYLE_DISPLAY) && style->display != STYLE_DISPLAY_BLOCK &&
       style->display != STYLE_DISPLAY_LIST_ITEM)) {
    return 0;
  }
  const Style *outer = &b->style[b->node[n->parent].style_id];
  if ((outer->flags & STYLE_DISPLAY) && outer->display != STYLE_DISPLAY_BLOCK &&
      outer->display != STYLE_DISPLAY_LIST_ITEM) {
    return 0;
  }
  layout_elem_defaults(n->tag, &margin, &padding, &size);
  if ((style->flags & STYLE_PADDING ? style->padding[side] : padding) > 0 ||
      css_border_width(style, side) > 0) {
    return 0;
  }
  return !side || !(style->flags & STYLE_HEIGHT) ||
         (style->height_mode != STYLE_PX && style->height_mode != STYLE_BORDER_PX &&
          style->height_mode != STYLE_PERCENT);
}

static int least_height(const Bundle *b, const Node *n) {
  const Style *style = &b->style[n->style_id];
  return (style->flags & STYLE_MIN_HEIGHT) ? style->min_height : 0;
}

/* Whether NODE is higher than its blocks because of its min-height. */
static int stretched(Bundle *b, const Node *n) {
  if (least_height(b, n) <= 0) {
    return 0;
  }
  for (int i = n->nkids - 1; i >= 0; i--) {
    const Node *child = &b->node[n->kids[i]];
    if (child->h && layout_breaks_line(b, n->kids[i])) {
      return child->y + child->h < n->y + n->h;
    }
  }
  return 1;
}

/* Which margins of the blocks in NODE lie outside it. It depends on the parent. */
static int margins_joined(Bundle *b, int index) {
  return css_is_page() ? margin_passes(b, index, 0) + 2 * margin_passes(b, index, 2)
                       : 0;
}

/* A block without a line, height, padding or border: its own margins join. */
static int margins_only(Bundle *b, int index) {
  const Node *n = &b->node[index];
  if (!margin_passes(b, index, 0) || !margin_passes(b, index, 2) ||
      layout_list_marked(b, index) || least_height(b, n) > 0 ||
      has_line(b, n, 0, n->text_length)) {
    return 0;
  }
  for (int i = 0; i < n->nkids; i++) {
    if (layout_breaks_line(b, n->kids[i]) && !margins_only(b, n->kids[i])) {
      return 0;
    }
  }
  return 1;
}

/* All margins of such a block. */
static Margins whole_margin(Bundle *b, int index) {
  const Node *n = &b->node[index];
  Margins margin = margins_join(own_margin(b, index, 0), own_margin(b, index, 2));
  for (int i = 0; i < n->nkids; i++) {
    if (layout_breaks_line(b, n->kids[i])) {
      margin = margins_join(margin, whole_margin(b, n->kids[i]));
    }
  }
  return margin;
}

/* The margin of a block together with those that lie in the same place. The one at its
 * bottom is known after its layout. */
static Margins block_margin(Bundle *b, int index, int side) {
  const Node *n = &b->node[index];
  Margins margin = own_margin(b, index, side);
  if (!margin_passes(b, index, side) || (side && stretched(b, n))) {
    return margin;
  }
  size_t at = side ? n->text_length : 0;
  for (int i = 0; i < n->nkids; i++) {
    int child = n->kids[side ? n->nkids - 1 - i : i];
    if (!layout_breaks_line(b, child)) {
      continue;
    }
    size_t offset = b->node[child].parent_text_offset;
    if (side ? has_line(b, n, offset, at) : has_line(b, n, at, offset)) {
      break;
    }
    at = offset;
    if (!margins_only(b, child)) {
      return margins_join(margin, block_margin(b, child, side));
    }
    margin = margins_join(margin, whole_margin(b, child));
  }
  return margin;
}

/* layout_flow for a page. */
static int page_flow(Bundle *b, Node *n, size_t start, int width, LayoutBox *box) {
  const int index = (int)(n - b->node);
  Margins open = {0};
  int outside = margin_passes(b, index, 0); /* the open margins lie above NODE */
  for (int i = 0; i <= n->nkids; i++) {
    int child = i < n->nkids ? n->kids[i] : -1;
    if (child >= 0 && b->node[child].inline_object && b->node[child].inline_offset) {
      continue;
    }
    int block = child >= 0 && layout_breaks_line(b, child);
    int space = outside ? 0 : open.above + open.below;
    if (child < 0 || block) {
      size_t end = child < 0 ? n->text_length : b->node[child].parent_text_offset;
      if (has_line(b, n, start, end)) {
        box->content_y += space;
        open = (Margins){0};
        outside = space = 0;
      }
      box->content_y = layout_node_text_range(b, n, start, end, width, box);
      box->first_line_advance = block ? 0 : box->first_line_advance;
      start = end;
    }
    if (child < 0) {
      break;
    }
    if (!block) {
      /* Out of the flow or without a box: it only learns where it would stand. */
      layout_node(b, child, box->content_x, box->content_y + space, width, box->color,
                  box->size, box->font, box->weight, box->italic);
      continue;
    }
    open = margins_join(open, block_margin(b, child, 0));
    int top = box->content_y + (outside ? 0 : open.above + open.below);
    Margins above = own_margin(b, child, 0), below = own_margin(b, child, 2);
    int bottom =
        layout_node(b, child, box->content_x, top - above.above - above.below, width,
                    box->color, box->size, box->font, box->weight, box->italic);
    if (margins_only(b, child)) {
      open = margins_join(open, whole_margin(b, child));
      continue;
    }
    box->content_y = bottom - below.above - below.below;
    open = block_margin(b, child, 2);
    outside = 0;
  }
  return box->content_y +
         (outside || margin_passes(b, index, 2) ? 0 : open.above + open.below);
}
