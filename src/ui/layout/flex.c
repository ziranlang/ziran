#include "internal.h"
#include "../tree.h"
#include "../choice.h"
#include "../gauge.h"
#include "../range.h"
#include "../scroll.h"
#include "../../platform/compat.h"
#include <limits.h>
#include <string.h>
#include "../css/border.h"
#include <math.h>
#include <stdlib.h>

int layout_preferred_width(Bundle *b, int idx, int available, float size, int font,
                           int weight, int italic, int sizing) {
  const int minimum = sizing & SIZE_MINIMUM;
  /* A percentage has nothing to refer to while the width around it is unknown. */
  const int no_percentage = sizing;
  Node *n = &b->node[idx];
  Style *st = &b->style[n->style_id];
  int dm, dp;
  float ds;
  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  int margins = (st->flags & STYLE_MARGIN) ? st->margin[1] + st->margin[3] : dm * 2;
  int padding = (st->flags & STYLE_PADDING) ? st->padding[1] + st->padding[3] : dp * 2;
  padding += css_border_width(st, 1) + css_border_width(st, 3);
  if (n->select_rows) {
    padding += CONTROL_GUTTER;
  }
  int edges_x = layout_box_edges_x(st, dp, 1);
  if (!minimum && (st->basis_mode == STYLE_PX ||
                   (st->basis_mode == STYLE_PERCENT && !no_percentage))) {
    int basis =
        (st->basis_mode == STYLE_PERCENT ? available * st->basis / 100 : st->basis) +
        edges_x;
    return layout_limit_width(st, basis > padding ? basis : padding, available,
                              edges_x) +
           margins;
  }
  if (st->basis_mode != STYLE_CONTENT && (st->flags & STYLE_WIDTH) &&
      st->width_mode != STYLE_AUTO &&
      !(no_percentage && st->width_mode == STYLE_PERCENT)) {
    return layout_limit_width(st, layout_resolve_width(st, available, 0, edges_x),
                              available, edges_x) +
           margins;
  }
  if (layout_node_kind(b, n) == ELEM_BLOCK) {
    int width = layout_ratio_width(st, dp);
    if (width >= 0) {
      return layout_limit_width(st, width, available, edges_x) + margins;
    }
  }
  size = (st->flags & STYLE_SIZE) ? st->size : (ds ? ds : size);
  font = (st->flags & STYLE_FONT) ? st->font : font;
  weight = (st->flags & STYLE_WEIGHT) ? st->weight : weight;
  italic = (st->flags & STYLE_ITALIC) ? st->italic : italic;
  int kind = layout_node_kind(b, n);
  if (minimum && (kind == ELEM_INPUT || kind == ELEM_IMG) &&
      (((st->flags & STYLE_WIDTH) && st->width_mode == STYLE_PERCENT) ||
       ((st->flags & STYLE_MAX_WIDTH) && st->max_width_mode == STYLE_PERCENT))) {
    return layout_limit_width(st, padding, available, edges_x) + margins;
  }
  if (kind == ELEM_INPUT) {
    int width = choice_kind(n) ? 20 : 140;
    if ((st->field_sizing || n->text_cols) && !n->select_prepared && width == 140 &&
        !ui_gauge_kind(n) && !range_kind(n)) {
      width = layout_field_width(
                  b, n, (TextFont){font, size, weight, italic, st->letter_spacing}) +
              padding;
    }
    return layout_limit_width(st, width, available, edges_x) + margins;
  }
  if (kind == ELEM_IMG) {
    if (n->child) {
      return layout_limit_width(st, n->child->scene.w, available, edges_x) + margins;
    }
    int edges_y = layout_box_edges_y(st, dp, 1);
    int width, height;
    layout_image_size(b, idx, layout_resolve_width(st, available, 0, edges_x),
                      layout_resolve_height(st, edges_y), available, edges_x, edges_y,
                      &width, &height);
    return width + margins;
  }
  if (kind == ELEM_BUTTON) {
    sizing |= SIZE_IN_BUTTON;
  }
  int width = layout_content_width(b, n, available, size, font, weight, italic, sizing);
  return layout_limit_width(st, width + padding, available, edges_x) + margins;
}

int layout_fitted_width(Bundle *b, int idx, int available, float size, int font,
                        int weight, int italic) {
  int width = layout_preferred_width(b, idx, available, size, font, weight, italic, 0);
  if (width <= available) {
    return width;
  }
  int minimum = layout_preferred_width(b, idx, available, size, font, weight, italic,
                                       SIZE_MINIMUM);
  return minimum > available ? (minimum < width ? minimum : width) : available;
}

int layout_line_break(const Node *node) {
  return node->tag == UI_TAG_br && node->inline_offset;
}

/* Whether the direct text of a flex or grid box stands beside elements. Each piece of
 * it is an item then. */
int layout_text_parted(const Node *n, const Style *st) {
  return n->nkids && n->text && (st->flags & STYLE_DISPLAY) &&
         (st->display == STYLE_DISPLAY_FLEX || st->display == STYLE_DISPLAY_GRID) &&
         n->text[strspn(n->text, " \t\n\r\f")];
}

/* A copy of the direct text of N from START up to CHILD, or to its end for -1. Moves
 * START there. Returns NULL for white space, which is not drawn. */
char *layout_text_piece(const Bundle *b, const Node *n, int child, size_t *start) {
  size_t from = *start;
  size_t end = child < 0 ? n->text_length : b->node[child].parent_text_offset;
  if (end < from || end > n->text_length) {
    bundle_fatal("invalid child text range");
  }
  *start = end;
  if (strspn(n->text + from, " \t\r\n\f") >= end - from) {
    return NULL;
  }
  char *text = strndup(n->text + from, end - from);
  if (!text) {
    bundle_fatal("cannot allocate the text of an item");
  }
  return text;
}

int layout_content_width(Bundle *b, const Node *n, int available, float size, int font,
                         int weight, int italic, int sizing) {
  const Style *st = &b->style[n->style_id];
  const TextFont face = {font, size, weight, italic, st->letter_spacing};
  int (*measure)(const Node *, const Style *, TextFont) =
      sizing & SIZE_MINIMUM ? layout_text_minimum : layout_text_width;
  const int parted = layout_text_parted(n, st);
  int width = parted     ? 0
              : n->nkids ? layout_lines_width(b, n, available, face, sizing)
                         : measure(n, st, face);
  if (n->select_label_length) {
    width += 2 * LIST_LABEL_INSET;
  }
  int row = (st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_FLEX &&
            st->direction != FLEX_COLUMN && st->direction != FLEX_COLUMN_REVERSE &&
            !((sizing & SIZE_MINIMUM) && st->wrap);
  int children = 0, count = 0;
  size_t start = 0;
  for (int i = 0; i <= n->nkids; i++) {
    int child = i < n->nkids ? n->kids[i] : -1;
    if (child >= 0 && layout_line_break(&b->node[child])) {
      continue;
    }
    char *text = parted ? layout_text_piece(b, n, child, &start) : NULL;
    if (text) {
      int w = measure(&(Node){.text = text, .text_length = strlen(text)}, st, face);
      children = row ? children + w : w > children ? w : children;
      count++;
      free(text);
    }
    if (child < 0) {
      break;
    }
    if (!layout_node_visible(b, child) ||
        layout_out_of_flow(&b->style[b->node[child].style_id]) ||
        layout_node_kind(b, &b->node[child]) == ELEM_INLINE ||
        b->node[child].inline_object) {
      continue;
    }
    /* The button has no definite width yet. A percentage on its label
     * resolves only after the button's natural size has been measured. */
    int w =
        layout_preferred_width(b, child, available, size, font, weight, italic, sizing);
    if (row) {
      children += w;
    } else if (w > children) {
      children = w;
    }
    count++;
  }
  if (row && count > 1) {
    int gap = (st->flags & STYLE_GAP) ? st->column_gap : 0;
    children += gap * (count - 1);
  }
  if (children > width) {
    width = children;
  }
  return width;
}

/* Stable sort by CSS order keeps document order for equal values. */
void *layout_items(int count, size_t size) {
  void *items = calloc(count ? (size_t)count : 1, size);
  if (!items) {
    bundle_fatal("cannot allocate %d layout items", count);
  }
  return items;
}

/* Stable low-byte then high-byte passes preserve source order for ties.
 * Bias the signed CSS order so negative values sort before zero. */
static void order_pass(const Bundle *b, const int *src, int *dst, int count,
                       unsigned shift) {
  int offsets[256] = {0};
  for (int i = 0; i < count; i++) {
    unsigned key = b->style[b->node[src[i]].style_id].order + 32768;
    offsets[(key >> shift) & 255]++;
  }
  int start = 0;
  for (int i = 0; i < 256; i++) {
    int size = offsets[i];
    offsets[i] = start;
    start += size;
  }
  for (int i = 0; i < count; i++) {
    unsigned key = b->style[b->node[src[i]].style_id].order + 32768;
    dst[offsets[(key >> shift) & 255]++] = src[i];
  }
}

void flex_order_items(Bundle *b, int *kids, int count) {
  /* Keep small and nearly ordered lists allocation-free. */
  int first = 1;
  while (first < count && b->style[b->node[kids[first - 1]].style_id].order <=
                              b->style[b->node[kids[first]].style_id].order) {
    first++;
  }
  int budget = count;
  for (int i = first; i < count; i++) {
    int kid = kids[i];
    short order = b->style[b->node[kid].style_id].order;
    int j = i - 1;
    while (j >= 0 && b->style[b->node[kids[j]].style_id].order > order) {
      kids[j + 1] = kids[j];
      j--;
    }
    kids[j + 1] = kid;
    budget -= i - j - 1;
    if (count >= 64 && budget < 0 && i + 1 < count) {
      int *scratch = layout_items(count, sizeof *scratch);
      order_pass(b, kids, scratch, count, 0);
      order_pass(b, scratch, kids, count, 8);
      free(scratch);
      return;
    }
  }
}

/* An item takes up its margins on the cross axis too. */
static int outer_height(const Bundle *b, const Node *n) {
  const Style *st = &b->style[n->style_id];
  int dm, dp;
  float ds;
  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  return n->h + ((st->flags & STYLE_MARGIN) ? st->margin[0] + st->margin[2] : dm * 2);
}

/* Main-axis free space distribution shares the justify-content scale. */
static double extra_base(int mode, double extra, int count, double *step) {
  double base = 0;
  *step = 0;
  if (mode == JUSTIFY_CENTER) {
    base = extra / 2;
  } else if (mode == JUSTIFY_END) {
    base = extra;
  } else if (mode == JUSTIFY_SPACE_BETWEEN && count > 1) {
    *step = extra / (count - 1);
  } else if (mode == JUSTIFY_SPACE_AROUND && count) {
    *step = extra / count;
    base = *step / 2;
  } else if (mode == JUSTIFY_SPACE_EVENLY && count) {
    *step = extra / (count + 1);
    base = *step;
  }
  return base;
}

/* The narrowest an item of a row may become: the minimum its style names, or else
 * what its contents need, up to the width its style names. */
static int item_minimum(Bundle *b, int index, int cw, float size, int font, int weight,
                        int italic) {
  const Node *node = &b->node[index];
  Style *cs = &b->style[node->style_id];
  int dm, dp;
  float ds;
  layout_elem_defaults(node->tag, &dm, &dp, &ds);
  int edges_x = layout_box_edges_x(cs, dp, 1);
  int margins = (cs->flags & STYLE_MARGIN) ? cs->margin[1] + cs->margin[3] : dm * 2;
  if (!layout_automatic_minimum(cs, STYLE_MIN_WIDTH)) {
    int padding =
        (cs->flags & STYLE_PADDING) ? cs->padding[1] + cs->padding[3] : dp * 2;
    return layout_limit_width(cs, padding, cw, edges_x) + margins;
  }
  Style saved = *cs;
  cs->flags &= ~STYLE_WIDTH;
  int minimum =
      layout_preferred_width(b, index, cw, size, font, weight, italic, SIZE_MINIMUM);
  *cs = saved;
  if ((cs->flags & STYLE_WIDTH) && cs->width_mode != STYLE_AUTO) {
    int width = layout_resolve_width(cs, cw, 0, edges_x) + margins;
    minimum = width < minimum ? width : minimum;
  }
  return minimum;
}

/* Line breaking already measured these minima, including zero. */
static int minimum_measured(const Style *style) {
  return (style->flags & STYLE_MIN_WIDTH) || style->basis_mode == STYLE_PX ||
         style->basis_mode == STYLE_PERCENT;
}

/* With an auto basis and a specified width, layout_preferred_width uses
 * the same resolved width that caps item_minimum. At exact fit the cap
 * proves that no descendant can widen the item. Overflow containers use
 * a padding minimum instead, and content bases ignore the specified width. */
static int minimum_fits(const Style *s) {
  return minimum_measured(s) ||
         (s->basis_mode == STYLE_AUTO && (s->flags & STYLE_WIDTH) &&
          s->width_mode != STYLE_AUTO && layout_automatic_minimum(s, STYLE_MIN_WIDTH));
}

static double line_factor(const Style *style, int grow) {
  if (grow) {
    return (style->flags & STYLE_GROW) ? style->grow : 0;
  }
  return (style->flags & STYLE_SHRINK) ? style->shrink : 1;
}

/* Fill one line's main-axis sizes: grow into free space or shrink under deficit,
 * within each item's minimum and maximum. MINIMUM starts as what the line was broken
 * with. */
static void fit_line(Bundle *b, const int *kids, int count, int gap, int cw,
                     int *widths, int *minimum, float size, int font, int weight,
                     int italic) {
  int remaining = cw - gap * (count - 1);
  for (int i = 0; i < count; i++) {
    remaining -= widths[i] > minimum[i] ? widths[i] : minimum[i];
  }
  int grow = remaining > 0;
  /* A row of fixed cells often fits exactly. With space left, only a grow
   * factor or a minimum can change a width. At exact fit the shrink pass
   * can still discover an unmeasured automatic minimum. */
  if (remaining >= 0) {
    int i = 0;
    for (; i < count; i++) {
      const Style *cs = &b->style[b->node[kids[i]].style_id];
      if (widths[i] < minimum[i] ||
          ((grow || !minimum_fits(cs)) && line_factor(cs, grow))) {
        break;
      }
    }
    if (i == count) {
      return;
    }
  }
  double *factors = layout_items(count, 2 * sizeof *factors),
         *weights = factors + count;
  int *maximum = layout_items(count, sizeof *maximum);
  remaining = cw - gap * (count - 1);
  for (int i = 0; i < count; i++) {
    const Node *node = &b->node[kids[i]];
    const Style *cs = &b->style[node->style_id];
    int dm, dp;
    float ds;
    layout_elem_defaults(node->tag, &dm, &dp, &ds);
    maximum[i] =
        layout_limit_width(cs, INT_MAX / 2, cw, layout_box_edges_x(cs, dp, 1)) +
        ((cs->flags & STYLE_MARGIN) ? cs->margin[1] + cs->margin[3] : dm * 2);
    factors[i] = line_factor(cs, grow);
    if (!grow && factors[i] && !minimum_measured(cs)) {
      minimum[i] = item_minimum(b, kids[i], cw, size, font, weight, italic);
    }
    if (minimum[i] > maximum[i]) {
      minimum[i] = maximum[i];
    }
    if (widths[i] < minimum[i] && (!grow || !factors[i])) {
      widths[i] = minimum[i];
    }
    weights[i] = grow ? factors[i] : widths[i] * factors[i];
    remaining -= widths[i];
  }
  flex_share(count, remaining, factors, weights, minimum, maximum, widths);
  free(maximum);
  free(factors);
}

/* Only an item of automatic height without automatic vertical margins stretches. */
static int stretches(const Style *cs, int align) {
  return (cs->align_self ? cs->align_self : align) == ALIGN_STRETCH &&
         !(cs->margin_auto & 5) &&
         !((cs->flags & STYLE_HEIGHT) && cs->height_mode != STYLE_AUTO);
}

/* Automatic vertical margins take the place of baseline alignment. */
static int baselined(const Style *cs, int align) {
  return (cs->align_self ? cs->align_self : align) == ALIGN_BASELINE &&
         !(cs->margin_auto & 5);
}

/* The highest baseline of the flex and grid boxes in NODE, or INT_MAX. */
static int nested_baseline(Bundle *b, const Node *node) {
  int first = INT_MAX;
  for (int i = 0; i < node->nkids; i++) {
    const Node *kid = &b->node[node->kids[i]];
    if (!layout_node_visible(b, node->kids[i]) ||
        layout_out_of_flow(&b->style[kid->style_id])) {
      continue;
    }
    const int y = kid->has_baseline ? kid->y + kid->baseline : nested_baseline(b, kid);
    first = y < first ? y : first;
  }
  return first;
}

/* The first baseline of an item that FROM to TO paint: its own as a flex or grid box,
 * that of its highest text, or else the bottom of its border box, as browsers make one
 * up. */
static int first_baseline(Bundle *b, const Node *item, LayoutMark from, LayoutMark to) {
  const App *scene = &b->scene;
  int first = item->has_baseline ? item->y + item->baseline : nested_baseline(b, item);
  for (int i = from.paint; !item->has_baseline && i < to.paint; i++) {
    const AppPaint *paint = &scene->paint[i];
    int y = INT_MAX;
    if (paint->line < 0) {
      continue;
    }
    if (paint->kind == PaintText) {
      const AppText *t = &scene->text[paint->index];
      if (t->text && *t->text) {
        y = t->y +
            platform_font_metrics(t->font, t->size, t->weight, t->italic).baseline;
      }
    } else if (paint->kind == PaintRect && paint->line) {
      y = scene->rect[paint->index].y + paint->line;
    } else if (paint->kind == PaintButton) {
      /* A button draws a label of one line in the middle of its box. */
      const AppButton *button = &scene->button[paint->index];
      if (button->label && *button->label) {
        const int letters = platform_text_height(button->font, button->size,
                                                 button->weight, button->italic);
        y = button->y + (button->h - letters) / 2 +
            platform_font_metrics(button->font, button->size, button->weight,
                                  button->italic)
                .baseline;
      }
    }
    /* What an ellipsis left out was moved a million pixels away. */
    if (y > -500000 && y < first) {
      first = y;
    }
  }
  const int bottom = item->y + item->h;
  if (first == INT_MAX) {
    return bottom;
  }
  if (item->scroll && layout_node_kind(b, item) == ELEM_BLOCK) {
    /* A scrollport aligns as if it were not scrolled, within its box. */
    first += item->has_baseline ? 0 : item->scroll->layout_y;
    first = first < item->y ? item->y : first > bottom ? bottom : first;
  }
  return first;
}

void layout_set_baseline(Bundle *b, Node *box, int y, int item, LayoutMark from,
                         LayoutMark to, LayoutMark start) {
  box->baseline = first_baseline(b, &b->node[item], from, to) - y;
  box->has_baseline = 1;
  /* It stands for the texts of all items from now on. */
  for (int i = start.paint; i < b->scene.npaint; i++) {
    b->scene.paint[i].line = -1;
  }
}

/* Where each line item starts on the main axis once automatic margins,
 * justify-content and the row direction are applied. */
static void place_line(const Bundle *b, const int *kids, const Style *st,
                       const int *widths, int first, int last, int gap, int cw,
                       int *offsets) {
  int count = last - first;
  int total = count > 1 ? gap * (count - 1) : 0;
  for (int i = first; i < last; i++) {
    total += widths[i];
  }
  int free = cw - total;
  if (free < 0) {
    free = 0;
  }
  /* Automatic margins take the free space before justify-content sees it. */
  int automatic = 0, taken = 0;
  for (int i = first; i < last; i++) {
    int margins = b->style[b->node[kids[i]].style_id].margin_auto;
    automatic += !!(margins & 8) + !!(margins & 2);
  }
  double base = 0, step = 0;
  if (free > 0 && !automatic) {
    base = extra_base((st->flags & STYLE_JUSTIFY) ? st->justify : JUSTIFY_START, free,
                      count, &step);
  }
  int reversed = (st->direction == FLEX_ROW_REVERSE) != st->text_direction;
  int at = 0;
  for (int i = first; i < last; i++) {
    int margins = b->style[b->node[kids[i]].style_id].margin_auto;
    int before = !!(margins & (reversed ? 2 : 8)),
        after = !!(margins & (reversed ? 8 : 2));
    taken += before;
    int leading = at + (int)round(automatic ? (double)free * taken / automatic
                                            : base + step * (i - first));
    taken += after;
    if (reversed) {
      offsets[i - first] = cw - leading - widths[i];
    } else {
      offsets[i - first] = leading;
    }
    at += widths[i] + (i + 1 < last ? gap : 0);
  }
}

int layout_flex_row(Bundle *b, Node *n, Style *st, int bx, int by, int bw, int cw,
                    int cy, unsigned long color, float size, int font, int weight,
                    int italic, int fixed_h) {
  const int most = n->nkids;
  int *kids = layout_items(most + 1, 12 * sizeof *kids);
  int *widths = kids + most, *minimum = widths + most, *heights = minimum + most;
  int *offsets = heights + most;
  int *line_of = offsets + most, *line_height = line_of + most;
  int *line_base = line_height + most, *line_first = line_base + most;
  /* Baseline alignment: how far below its top an item's baseline stands, and the
   * same for the line, with the height of the items on it. */
  int *ascent = line_first + most + 1, *line_ascent = ascent + most;
  int *line_group = line_ascent + most;
  int nk = 0;
  int wrap = st->wrap;
  int gap = (st->flags & STYLE_GAP) ? st->column_gap : 0;
  int cross_gap = (st->flags & STYLE_GAP) ? st->row_gap : 0;
  int align = (st->flags & STYLE_ALIGN) ? st->align : ALIGN_STRETCH;
  int padding = st->padding[0] + st->padding[2];

  for (int i = 0; i < n->nkids; i++) {
    if (layout_node_visible(b, n->kids[i]) &&
        !layout_out_of_flow(&b->style[b->node[n->kids[i]].style_id])) {
      kids[nk++] = n->kids[i];
    }
  }
  flex_order_items(b, kids, nk);

  if (nk == 0) {
    n->x = bx;
    n->y = by;
    n->w = bw;
    n->h = fixed_h >= 0 ? fixed_h : st->padding[0] + st->padding[2];
    free(kids);
    return by + n->h;
  }

  LayoutMark *marks = layout_items(2 * nk, sizeof *marks), *ends = marks + nk;
  for (int i = 0; i < nk; i++) {
    Node *child = &b->node[kids[i]];
    Style *cs = &b->style[child->style_id];
    unsigned limited = cs->flags & STYLE_MIN_WIDTH;
    if (minimum_measured(cs)) {
      minimum[i] = item_minimum(b, kids[i], cw, size, font, weight, italic);
    }
    /* An item grows or shrinks from its own size, whatever its minimum is. */
    cs->flags &= ~limited;
    widths[i] = layout_preferred_width(b, kids[i], cw, size, font, weight, italic, 0);
    cs->flags |= limited;
    if (widths[i] < 0) {
      widths[i] = 0;
    }
  }

  /* Wrap items into lines on their preferred widths. */
  int lines = 1, cursor = widths[0] > minimum[0] ? widths[0] : minimum[0];
  line_of[0] = 0;
  line_first[0] = 0;
  for (int i = 1; i < nk; i++) {
    int width = widths[i] > minimum[i] ? widths[i] : minimum[i];
    int step = cursor + gap + width;
    if (wrap && cw > 0 && cursor > 0 && step > cw) {
      line_first[lines++] = i;
      cursor = width;
    } else {
      cursor = step;
    }
    line_of[i] = lines - 1;
  }
  line_first[lines] = nk;

  /* A definite single line already has its final cross size. Give stretched
   * items that size immediately, including percentage-sized descendants.
   * Measuring them at auto height first would discard the entire row. */
  int dm, dp;
  float ds;
  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  int edges_y = layout_box_edges_y(st, dp, 0);
  int definite = !wrap && fixed_h >= 0;
  int inner = definite ? layout_limit_height(st, fixed_h, edges_y) - padding : 0;
  if (inner < 0) {
    inner = 0;
  }
  const int wanted = b->baseline_wanted;
  for (int line = 0; line < lines; line++) {
    int first = line_first[line];
    fit_line(b, kids + first, line_first[line + 1] - first, gap, cw, widths + first,
             minimum + first, size, font, weight, italic);
    place_line(b, kids, st, widths, line_first[line], line_first[line + 1], gap, cw,
               offsets);
    /* First layout pass measures item heights at their final x. */
    for (int i = line_first[line]; i < line_first[line + 1]; i++) {
      marks[i] = layout_scene_mark(b);
      Node *child = &b->node[kids[i]];
      Style *cs = &b->style[child->style_id], saved = *cs;
      int dm, dp;
      float ds;
      layout_elem_defaults(child->tag, &dm, &dp, &ds);
      int margins = (cs->flags & STYLE_MARGIN) ? cs->margin[1] + cs->margin[3] : dm * 2;
      if (definite && stretches(cs, align)) {
        int outside =
            (cs->flags & STYLE_MARGIN) ? cs->margin[0] + cs->margin[2] : dm * 2;
        cs->flags |= STYLE_HEIGHT;
        cs->height_mode = STYLE_BORDER_PX;
        cs->height = layout_limit_height(cs, inner > outside ? inner - outside : 0,
                                         layout_box_edges_y(cs, dp, 1));
      }
      cs->flags |= STYLE_WIDTH;
      cs->width_mode = STYLE_BORDER_PX;
      cs->width = widths[i] > margins ? widths[i] - margins : 0;
      b->baseline_wanted = wanted || baselined(cs, align);
      layout_node(b, kids[i], bx + st->padding[3] + offsets[i - line_first[line]], cy,
                  widths[i], color, size, font, weight, italic);
      b->baseline_wanted = wanted;
      *cs = saved;
      ends[i] = layout_scene_mark(b);
      heights[i] = outer_height(b, child);
    }
  }
  for (int line = 0; line < lines; line++) {
    int height = 0, above = 0, below = 0;
    for (int i = line_first[line]; i < line_first[line + 1]; i++) {
      if (heights[i] > height) {
        height = heights[i];
      }
      /* The items that share the baseline need room above and below it. */
      if (baselined(&b->style[b->node[kids[i]].style_id], align)) {
        const Node *child = &b->node[kids[i]];
        ascent[i] = first_baseline(b, child, marks[i], ends[i]) - cy;
        above = ascent[i] > above ? ascent[i] : above;
        below = heights[i] - ascent[i] > below ? heights[i] - ascent[i] : below;
      }
    }
    line_ascent[line] = above;
    line_group[line] = above + below;
    line_height[line] = above + below > height ? above + below : height;
  }

  /* A nowrap container has one line spanning its used inner cross size.
   * Center/end alignment and stretching must use that space, including a
   * definite height or a min/max-height constraint, rather than item height. */
  if (!wrap) {
    int height = layout_limit_height(
        st, fixed_h >= 0 ? fixed_h : line_height[0] + padding, edges_y);
    line_height[0] = height > padding ? height - padding : 0;
  }

  /* Lines share the free height unless align-content says otherwise. */
  if (wrap && fixed_h >= 0 && !st->align_content) {
    int free =
        layout_limit_height(st, fixed_h, edges_y) - padding - cross_gap * (lines - 1);
    for (int line = 0; line < lines; line++) {
      free -= line_height[line];
    }
    for (int line = 0, given = 0; free > 0 && line < lines; line++) {
      int share = (int)round((double)free * (line + 1) / lines) - given;
      line_height[line] += share;
      given += share;
    }
  }

  /* Restoring a line discards every later line's paint and owned text too.
   * Rebuild that entire suffix in order, using fresh marks even on lines
   * whose measured heights already fit. */
  int rebuilding = 0;
  for (int line = 0; !definite && line < lines; line++) {
    int height = line_height[line];
    int stretch = 0;
    for (int i = line_first[line]; i < line_first[line + 1]; i++) {
      Style *cs = &b->style[b->node[kids[i]].style_id];
      stretch |= heights[i] != height && stretches(cs, align);
    }
    if (!rebuilding) {
      if (!stretch) {
        continue;
      }
      layout_scene_restore(b, marks[line_first[line]]);
      rebuilding = 1;
    }
    place_line(b, kids, st, widths, line_first[line], line_first[line + 1], gap, cw,
               offsets);
    for (int i = line_first[line]; i < line_first[line + 1]; i++) {
      Node *child = &b->node[kids[i]];
      Style *cs = &b->style[child->style_id], saved = *cs;
      int dm, dp;
      float ds;
      layout_elem_defaults(child->tag, &dm, &dp, &ds);
      int margins = (cs->flags & STYLE_MARGIN) ? cs->margin[1] + cs->margin[3] : dm * 2;
      int outside = heights[i] - child->h;
      if (stretch && stretches(cs, align)) {
        cs->flags |= STYLE_HEIGHT;
        cs->height_mode = STYLE_BORDER_PX;
        cs->height =
            layout_limit_height(cs, height - outside, layout_box_edges_y(cs, dp, 1));
      }
      cs->flags |= STYLE_WIDTH;
      cs->width_mode = STYLE_BORDER_PX;
      cs->width = widths[i] > margins ? widths[i] - margins : 0;
      layout_clear_clips(b, kids[i]);
      marks[i] = layout_scene_mark(b);
      b->baseline_wanted = wanted || baselined(cs, align);
      layout_node(b, kids[i], bx + st->padding[3] + offsets[i - line_first[line]], cy,
                  widths[i], color, size, font, weight, italic);
      b->baseline_wanted = wanted;
      ends[i] = layout_scene_mark(b);
      heights[i] = outer_height(b, child);
      *cs = saved;
    }
    for (int i = line_first[line]; i < line_first[line + 1]; i++) {
      if (heights[i] > height) {
        height = heights[i];
      }
    }
    if (wrap) {
      line_height[line] = height;
    }
  }

  int content = 0;
  for (int line = 0; line < lines; line++) {
    if (line) {
      content += cross_gap;
    }
    content += line_height[line];
  }
  int height =
      layout_limit_height(st, fixed_h >= 0 ? fixed_h : content + padding, edges_y);
  int extra = height - padding - content;
  if (extra < 0) {
    extra = 0;
  }

  /* align-content positions whole lines; wrap-reverse stacks them from the
   * bottom edge of the content box. */
  double base = 0, step = 0;
  if (wrap && fixed_h >= 0 && st->align_content) {
    base = extra_base(st->align_content - 1, extra, lines, &step);
  }
  const int reverse = wrap == FLEX_WRAP_REVERSE;
  int offset = 0;
  for (int line = 0; line < lines; line++) {
    int place = offset + (int)round(base + step * line);
    line_base[line] = reverse ? height - padding - place - line_height[line] : place;
    offset += line_height[line] + cross_gap;
  }

  for (int i = 0; i < nk; i++) {
    Style *cs = &b->style[b->node[kids[i]].style_id];
    int self = cs->align_self ? cs->align_self : align;
    int dy = line_base[line_of[i]], free = line_height[line_of[i]] - heights[i];
    if (cs->margin_auto & 5) {
      dy += free <= 0 || !(cs->margin_auto & 1) ? 0
            : (cs->margin_auto & 4)             ? free / 2
                                                : free;
    } else if (self == ALIGN_BASELINE) {
      /* The items on the baseline sit at the start of the line as one group. */
      int line = line_of[i];
      dy += line_ascent[line] - ascent[i] +
            (reverse ? line_height[line] - line_group[line] : 0);
    } else if (reverse && self != ALIGN_CENTER) {
      /* The lines start at the bottom, and so do their items. */
      dy += self == ALIGN_END ? 0 : free;
    } else if (self == ALIGN_CENTER) {
      dy += (line_height[line_of[i]] - heights[i]) / 2;
    } else if (self == ALIGN_END) {
      dy += line_height[line_of[i]] - heights[i];
    }
    if (dy) {
      layout_scene_shift(b, marks[i], ends[i], 0, dy);
      layout_shift_nodes(b, kids[i], 0, dy);
    }
  }

  if (wanted) {
    /* The top line gives the baseline: an item that aligns by it, or else the first. */
    const int top = reverse ? lines - 1 : 0;
    int chosen = line_first[top];
    for (int i = chosen; i < line_first[top + 1]; i++) {
      if (baselined(&b->style[b->node[kids[i]].style_id], align)) {
        chosen = i;
        break;
      }
    }
    layout_set_baseline(b, n, by, kids[chosen], marks[chosen], ends[chosen], marks[0]);
  }
  free(marks);
  free(kids);
  n->x = bx;
  n->y = by;
  n->w = bw;
  n->h = height;
  return by + n->h;
}
