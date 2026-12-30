#include "internal.h"
#include "../choice.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>

static int definite_basis(const Style *s, int available) {
  return s->basis_mode == STYLE_PX ||
         (s->basis_mode == STYLE_PERCENT && available >= 0);
}

int layout_automatic_minimum(const Style *s, int minimum_flag) {
  return !(s->flags & minimum_flag) && s->overflow_x < OVERFLOW_HIDDEN &&
         s->overflow_y < OVERFLOW_HIDDEN;
}

static int natural_minimum(const Style *s) {
  return layout_automatic_minimum(s, STYLE_MIN_HEIGHT);
}

void flex_share(int count, int remaining, const double *factors, const double *weights,
                const int *minimum, const int *maximum, int *sizes) {
  const int initial = remaining;
  int *frozen = layout_items(count, sizeof *frozen);
  for (int iteration = 0; remaining && iteration < count; iteration++) {
    double total = 0, factor_total = 0;
    for (int i = 0; i < count; i++) {
      if (!frozen[i]) {
        total += weights[i];
        factor_total += factors[i];
      }
    }
    if (!total) {
      break;
    }
    double cumulative = 0;
    int previous = 0, space = remaining, limited = 0;
    if (factor_total < 1 && fabs(initial * factor_total) < abs(space)) {
      space = (int)round(initial * factor_total);
    }
    if (!space) {
      break;
    }
    for (int i = 0; i < count; i++) {
      if (!frozen[i] && weights[i] > 0) {
        cumulative += space * weights[i] / total;
        int assigned = (int)round(cumulative), next = sizes[i] + assigned - previous;
        previous = assigned;
        if (next < minimum[i]) {
          next = minimum[i];
          frozen[i] = 1;
          limited = 1;
        }
        if (next > maximum[i]) {
          next = maximum[i];
          frozen[i] = 1;
          limited = 1;
        }
        remaining -= next - sizes[i];
        sizes[i] = next;
      }
    }
    if (!limited) {
      break;
    }
  }
  free(frozen);
}

/* Freeze items at their min/max sizes, then redistribute the remaining space.
 * Scroll containers have a zero automatic minimum; ordinary content keeps its
 * natural minimum unless the stylesheet explicitly sets min-height. */
static void distribute(Bundle *b, const int *kids, int count, int available,
                       int basis_available, int *heights) {
  int *minimum = layout_items(count, 2 * sizeof *minimum), *maximum = minimum + count;
  double *weights = layout_items(count, 2 * sizeof *weights),
         *factors = weights + count;
  for (int i = 0; i < count; i++) {
    Node *n = &b->node[kids[i]];
    Style *s = &b->style[n->style_id];
    int dm, dp;
    float ds;
    layout_elem_defaults(n->tag, &dm, &dp, &ds);
    int padding = (s->flags & STYLE_PADDING) ? s->padding[0] + s->padding[2] : dp * 2;
    int edges_y = layout_box_edges_y(s, dp, 1);
    minimum[i] = (s->flags & STYLE_MIN_HEIGHT) ? s->min_height + edges_y
                 : natural_minimum(s)          ? heights[i]
                                               : 0;
    if (minimum[i] < padding) {
      minimum[i] = padding;
    }
    maximum[i] = (s->flags & STYLE_MAX_HEIGHT) ? s->max_height + edges_y : INT_MAX;
    if (maximum[i] < minimum[i]) {
      maximum[i] = minimum[i];
    }
    if (definite_basis(s, basis_available)) {
      int basis = (s->basis_mode == STYLE_PERCENT ? basis_available * s->basis / 100
                                                  : s->basis) +
                  edges_y;
      heights[i] = basis < minimum[i]   ? minimum[i]
                   : basis > maximum[i] ? maximum[i]
                                        : basis;
    }
  }
  int remaining = available;
  for (int i = 0; i < count; i++) {
    remaining -= heights[i];
  }
  int grow = remaining > 0;
  for (int i = 0; i < count; i++) {
    Style *s = &b->style[b->node[kids[i]].style_id];
    factors[i] = grow ? ((s->flags & STYLE_GROW) ? s->grow : 0)
                      : ((s->flags & STYLE_SHRINK) ? s->shrink : 1);
    weights[i] = grow ? factors[i] : heights[i] * factors[i];
  }
  flex_share(count, remaining, factors, weights, minimum, maximum, heights);
  free(weights);
  free(minimum);
}

/* Only stretching gives an item the width of the column. Any other alignment and
 * automatic side margins leave an automatic width at what the contents need. */
static void fit_width(Bundle *b, int index, int align, int column, float size, int font,
                      int weight, int italic) {
  Node *child = &b->node[index];
  Style *cs = &b->style[child->style_id];
  int self = cs->align_self ? cs->align_self : align, kind = layout_node_kind(b, child);
  /* Boxes fill the column by themselves. A checkbox or radio button keeps its size. */
  int controls = kind == ELEM_INPUT && !choice_kind(child);
  if ((controls || (kind == ELEM_IMG && cs->contain_size)) && self == ALIGN_STRETCH &&
      !(cs->margin_auto & 10) &&
      (!(cs->flags & STYLE_WIDTH) || cs->width_mode == STYLE_AUTO)) {
    int margins = (cs->flags & STYLE_MARGIN) ? cs->margin[1] + cs->margin[3] : 0;
    cs->flags |= STYLE_WIDTH;
    cs->width_mode = STYLE_BORDER_PX;
    cs->width = column > margins ? column - margins : 0;
    return;
  }
  if ((self == ALIGN_STRETCH && !(cs->margin_auto & 10)) || kind != ELEM_BLOCK ||
      ((cs->flags & STYLE_WIDTH) && cs->width_mode != STYLE_AUTO)) {
    return;
  }
  int dm, dp;
  float ds;
  layout_elem_defaults(child->tag, &dm, &dp, &ds);
  int margins = (cs->flags & STYLE_MARGIN) ? cs->margin[1] + cs->margin[3] : dm * 2;
  /* The flex basis of a column item is a height. */
  int basis = cs->basis_mode;
  cs->basis_mode = STYLE_AUTO;
  int width =
      layout_fitted_width(b, index, column, size, font, weight, italic) - margins;
  cs->basis_mode = basis;
  if (width != column - margins) {
    cs->flags |= STYLE_WIDTH;
    cs->width_mode = STYLE_BORDER_PX;
    cs->width = width > 0 ? width : 0;
  }
}

/* The final pass gives each child a definite height. A plain block or
 * single centered row whose height did not change already has its final
 * geometry unless a child can resolve a percentage or start stretching. */
static int final_at_measured_height(const Bundle *b, const Node *node) {
  const Style *s = &b->style[node->style_id];
  if (layout_node_kind(b, node) != ELEM_BLOCK || s->aspect_ratio > 0 ||
      s->position != POSITION_STATIC || node->select_rows || s->old_box ||
      s->basis_mode == STYLE_CONTENT || node->inline_object) {
    return 0;
  }
  int row = s->display == STYLE_DISPLAY_FLEX;
  if (row ? (s->wrap ||
             (s->direction != FLEX_ROW && s->direction != FLEX_ROW_REVERSE) ||
             layout_text_parted(node, s))
          : (s->display != STYLE_DISPLAY_DEFAULT &&
             s->display != STYLE_DISPLAY_BLOCK)) {
    return 0;
  }
  int align = (s->flags & STYLE_ALIGN) ? s->align : ALIGN_STRETCH;
  for (int i = 0; i < node->nkids; i++) {
    const Style *child = &b->style[b->node[node->kids[i]].style_id];
    if (((child->flags & STYLE_HEIGHT) && child->height_mode == STYLE_PERCENT) ||
        (row && (child->align_self ? child->align_self : align) == ALIGN_STRETCH)) {
      return 0;
    }
  }
  return 1;
}

int layout_flex_column(Bundle *b, Node *n, Style *st, int bx, int by, int bw, int cw,
                       int cy, unsigned long color, float size, int font, int weight,
                       int italic, int fixed_h) {
  const int most = n->nkids;
  int *kids = layout_items(most, 4 * sizeof *kids), *heights = kids + most;
  int *bottoms = heights + most, *sizes = bottoms + most;
  LayoutMark *marks = layout_items(2 * most, sizeof *marks), *ends = marks + most,
             start = layout_scene_mark(b);
  int count = 0, gap = (st->flags & STYLE_GAP) ? st->row_gap : 0, ycur = 0,
      margin_sum = 0;
  int align = (st->flags & STYLE_ALIGN) ? st->align : ALIGN_STRETCH;
  int justify = (st->flags & STYLE_JUSTIFY) ? st->justify : JUSTIFY_START;
  int reversed = st->direction == FLEX_COLUMN_REVERSE;
  for (int i = 0; i < n->nkids; i++) {
    if (layout_node_visible(b, n->kids[i]) &&
        !layout_out_of_flow(&b->style[b->node[n->kids[i]].style_id])) {
      kids[count++] = n->kids[i];
    }
  }
  flex_order_items(b, kids, count);
  int dm, dp;
  float ds;
  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  int padding = st->padding[0] + st->padding[2];
  int edges_y = layout_box_edges_y(st, dp, 0);
  int height = fixed_h >= 0 ? layout_limit_height(st, fixed_h, edges_y) : -1;
  int basis_available = fixed_h >= 0 ? height - padding : -1;
  int changed = 0, prefix = count;
  for (int i = 0; i < count; i++) {
    Node *child = &b->node[kids[i]];
    Style *cs = &b->style[child->style_id];
    int dm, dp;
    float ds;
    layout_elem_defaults(child->tag, &dm, &dp, &ds);
    margin_sum += (cs->flags & STYLE_MARGIN) ? cs->margin[0] + cs->margin[2] : dm * 2;
    if (i) {
      ycur += gap;
    }
    /* When neither the basis nor the minimum uses intrinsic height, the
       distribution pass overwrites the measurement. Lay out this subtree
       just once, at its allocated height, even when that height is zero. */
    if (fixed_h >= 0 && definite_basis(cs, basis_available) && !natural_minimum(cs)) {
      heights[i] = 0;
      if (!changed) {
        prefix = i;
      }
      changed = 1;
      continue;
    }
    marks[i] = layout_scene_mark(b);
    Style saved = *cs;
    if (cs->basis_mode == STYLE_CONTENT) {
      cs->flags &= ~STYLE_HEIGHT;
    }
    fit_width(b, kids[i], align, cw, size, font, weight, italic);
    ycur = layout_node(b, kids[i], bx + st->padding[3], cy + ycur, cw, color, size,
                       font, weight, italic) -
           cy;
    *cs = saved;
    ends[i] = layout_scene_mark(b);
    heights[i] = child->h;
    bottoms[i] = ycur;
  }
  if (fixed_h < 0) {
    for (int i = 0; i < count; i++) {
      Node *child = &b->node[kids[i]];
      Style *cs = &b->style[child->style_id];
      if (cs->basis_mode == STYLE_PX) {
        int dm, dp;
        float ds;
        layout_elem_defaults(child->tag, &dm, &dp, &ds);
        int child_edges = layout_box_edges_y(cs, dp, 1);
        int minimum = (cs->flags & STYLE_MIN_HEIGHT) ? cs->min_height + child_edges
                      : natural_minimum(cs)          ? heights[i]
                                                     : 0;
        int basis = layout_limit_height(cs, cs->basis + child_edges, child_edges);
        if (basis < minimum) {
          basis = minimum;
        }
        ycur += basis - heights[i];
      }
    }
    height = layout_limit_height(st, ycur + padding, edges_y);
  }
  int available = height - padding - margin_sum - (count > 1 ? gap * (count - 1) : 0);
  for (int i = 0; i < count; i++) {
    sizes[i] = heights[i];
  }
  distribute(b, kids, count, available, basis_available, sizes);
  for (int i = 0; i < count; i++) {
    changed |= sizes[i] != heights[i];
  }
  if (changed) {
    /* Keep the leading measurements in paint order. The first deferred or
     * resized item invalidates every later origin and paint range. */
    int first = 0;
    while (first < prefix && sizes[first] == heights[first] &&
           final_at_measured_height(b, &b->node[kids[first]])) {
      first++;
    }
    layout_scene_restore(b, first ? ends[first - 1] : start);
    ycur = first ? bottoms[first - 1] : 0;
    for (int i = first; i < count; i++) {
      Style *cs = &b->style[b->node[kids[i]].style_id], saved = *cs;
      cs->flags |= STYLE_HEIGHT;
      cs->height_mode = STYLE_BORDER_PX;
      cs->height = sizes[i];
      fit_width(b, kids[i], align, cw, size, font, weight, italic);
      layout_clear_clips(b, kids[i]);
      if (i) {
        ycur += gap;
      }
      marks[i] = layout_scene_mark(b);
      ycur = layout_node(b, kids[i], bx + st->padding[3], cy + ycur, cw, color, size,
                         font, weight, italic) -
             cy;
      ends[i] = layout_scene_mark(b);
      *cs = saved;
    }
  }
  int extra = height - padding - ycur;
  if (extra < 0) {
    extra = 0;
  }
  /* Automatic margins take the free space before justify-content sees it. */
  int automatic = 0, taken = 0;
  for (int i = 0; i < count; i++) {
    int margins = b->style[b->node[kids[i]].style_id].margin_auto;
    automatic += !!(margins & 1) + !!(margins & 4);
  }
  int base = automatic                                  ? 0
             : justify == JUSTIFY_CENTER                ? extra / 2
             : justify == JUSTIFY_END                   ? extra
             : justify == JUSTIFY_SPACE_AROUND && count ? extra / count / 2
             : justify == JUSTIFY_SPACE_EVENLY && count ? extra / (count + 1)
                                                        : 0;
  int step = automatic                                       ? 0
             : justify == JUSTIFY_SPACE_BETWEEN && count > 1 ? extra / (count - 1)
             : justify == JUSTIFY_SPACE_AROUND && count      ? extra / count
             : justify == JUSTIFY_SPACE_EVENLY && count      ? extra / (count + 1)
                                                             : 0;
  for (int i = 0; i < count; i++) {
    int origin = b->node[kids[i]].x - (bx + st->padding[3]);
    Style *cs = &b->style[b->node[kids[i]].style_id];
    int self = cs->align_self ? cs->align_self : align;
    int dx = (cs->margin_auto & 10) ||
                     (!st->text_direction && self != ALIGN_CENTER && self != ALIGN_END)
                 ? 0
                 : layout_side(b, kids[i], 0, cw, self, st->text_direction) - origin;
    int dy = base + step * i;
    if (automatic) {
      taken += !!(cs->margin_auto & (reversed ? 4 : 1));
      dy += extra * taken / automatic;
      taken += !!(cs->margin_auto & (reversed ? 1 : 4));
    }
    /* column-reverse mirrors the stacked items within the content box. */
    if (reversed) {
      Node *child = &b->node[kids[i]];
      int content_box = height - padding;
      int margin_delta = (cs->flags & STYLE_MARGIN) ? cs->margin[0] - cs->margin[2] : 0;
      dy = cy + content_box - (child->y - cy) - child->h - child->y + margin_delta - dy;
    }
    if (dx || dy) {
      layout_scene_shift(b, marks[i], ends[i], dx, dy);
      layout_shift_nodes(b, kids[i], dx, dy);
    }
  }
  if (b->baseline_wanted && count) {
    const int top = reversed ? count - 1 : 0;
    layout_set_baseline(b, n, by, kids[top], marks[top], ends[top], start);
  }
  free(marks);
  free(kids);
  n->x = bx;
  n->y = by;
  n->w = bw;
  n->h = height;
  return by + height;
}
