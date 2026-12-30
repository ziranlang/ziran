#include "internal.h"
#include "../css/grid.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Intrinsic text contributions use the same font host as painted text. Child
 * blocks contribute their widest line; row flex boxes contribute their sum. */
static void intrinsic(Bundle *b, int index, float size, int font, int weight,
                      int italic, unsigned depth, double *minimum, double *maximum) {
  Node *node = &b->node[index];
  Style *st = &b->style[node->style_id];
  *minimum = *maximum = 0;
  if (depth > 64 || !layout_node_visible(b, index) || layout_out_of_flow(st)) {
    return;
  }
  if ((st->flags & STYLE_WIDTH) && st->width_mode == STYLE_PX) {
    int dm, dp;
    float ds;
    layout_elem_defaults(node->tag, &dm, &dp, &ds);
    int edges_x = layout_box_edges_x(st, dp, 1);
    *minimum = *maximum =
        layout_limit_width(st, st->width + edges_x, st->width, edges_x);
    return;
  }
  if (st->flags & STYLE_SIZE) {
    size = st->size;
  }
  if (st->flags & STYLE_FONT) {
    font = st->font;
  }
  if (st->flags & STYLE_WEIGHT) {
    weight = st->weight;
  }
  if (st->flags & STYLE_ITALIC) {
    italic = st->italic;
  }
  const TextFont face = {font, size, weight, italic, st->letter_spacing};
  if (node->nkids && !layout_text_parted(node, st)) {
    *minimum = layout_lines_width(b, node, 0, face, SIZE_MINIMUM);
    *maximum = layout_lines_width(b, node, 0, face, SIZE_IN_BUTTON);
  } else {
    *minimum = layout_text_minimum(node, st, face);
    *maximum = layout_text_width(node, st, face);
  }
  int row = (st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_FLEX &&
            (!(st->flags & STYLE_DIRECTION) || !st->direction);
  for (int i = 0; i < node->nkids; i++) {
    double lo, hi;
    if (b->node[node->kids[i]].inline_object) {
      continue; /* It is in a line. */
    }
    intrinsic(b, node->kids[i], size, font, weight, italic, depth + 1, &lo, &hi);
    if (row) {
      *minimum += lo;
      *maximum += hi;
    } else {
      *minimum = fmax(*minimum, lo);
      *maximum = fmax(*maximum, hi);
    }
  }
  double edges = (st->flags & STYLE_PADDING) ? st->padding[1] + st->padding[3] : 0;
  if (st->flags & STYLE_MARGIN) {
    edges += st->margin[1] + st->margin[3];
  }
  *minimum = fmax(0, *minimum + edges);
  *maximum = fmax(*minimum, *maximum + edges);
}

static CssGridTracks tracks(const CssGridTracks *explicit,
                            const CssGridTracks *implicit, unsigned count) {
  CssGridTracks result = {.count = count};
  unsigned before = explicit ? explicit->count : 0;
  for (unsigned i = 0; i < count; i++) {
    if (i < before) {
      result.tracks[i] = explicit->tracks[i];
    } else if (implicit && implicit->count) {
      result.tracks[i] = implicit->tracks[(i - before) % implicit->count];
    } else {
      result.tracks[i].min.unit = result.tracks[i].max.unit = CSS_GRID_AUTO;
    }
  }
  return result;
}

static int pixel(double value) {
  return (int)fmin(1000000000, fmax(0, floor(value + .5)));
}

static int extent(const double *offset, unsigned start, unsigned count, int gap) {
  return pixel(offset[start + count] - offset[start] - gap);
}

static void contribution(double *lo, double *hi, unsigned start, unsigned count,
                         double minimum, double maximum, int gap) {
  minimum = fmax(0, minimum - gap * (count - 1)) / count;
  maximum = fmax(minimum, (maximum - gap * (count - 1)) / count);
  for (unsigned i = start; i < start + count; i++) {
    lo[i] = fmax(lo[i], minimum);
    hi[i] = fmax(hi[i], maximum);
  }
}

static unsigned horizontal(const Style *container, const Style *item) {
  return item->justify_self         ? item->justify_self
         : container->justify_items ? container->justify_items
                                    : 4;
}

static void item_width(Style *st, unsigned alignment, int cell,
                       double intrinsic_width) {
  if (!(st->flags & STYLE_WIDTH) || st->width_mode == STYLE_AUTO) {
    int margins = st->flags & STYLE_MARGIN ? st->margin[1] + st->margin[3] : 0;
    st->width = alignment == 4 ? (cell > margins ? cell - margins : 0)
                               : pixel(fmin(fmax(0, cell - margins), intrinsic_width));
    st->width_mode = STYLE_BORDER_PX;
    st->flags |= STYLE_WIDTH;
  }
}

int layout_grid(Bundle *b, Node *node, Style *st, int x, int y, int width,
                int content_width, int content_y, unsigned long color, float size,
                int font, int weight, int italic, int fixed_height) {
  int *kids = layout_items(node->nkids, sizeof *kids), count = 0;
  CssGridItem *items = layout_items(node->nkids, sizeof *items);
  double *preferred = layout_items(node->nkids, sizeof *preferred);
  int column_gap = st->flags & STYLE_GAP ? st->column_gap : 0;
  int row_gap = st->flags & STYLE_GAP ? st->row_gap : 0;
  for (int i = 0; i < node->nkids; i++) {
    int child = node->kids[i];
    if (layout_node_visible(b, child) &&
        !layout_out_of_flow(&b->style[b->node[child].style_id])) {
      kids[count++] = child;
    }
  }
  flex_order_items(b, kids, count);
  for (int i = 0; i < count; i++) {
    Style *child = &b->style[b->node[kids[i]].style_id];
    memcpy(items[i].column, child->grid_column, sizeof items[i].column);
    memcpy(items[i].row, child->grid_row, sizeof items[i].row);
  }
  unsigned columns =
      st->grid_columns && st->grid_columns->count ? st->grid_columns->count : 1;
  unsigned rows = st->grid_rows ? st->grid_rows->count : 0;
  if (!css_grid_place(items, count, &columns, &rows, st->grid_flow)) {
    bundle_fatal("grid placement exceeds the 64 by 64 track limit");
  }
  CssGridTracks column_tracks =
      tracks(st->grid_columns, st->grid_auto_columns, columns);
  CssGridTracks row_tracks = tracks(st->grid_rows, st->grid_auto_rows, rows);
  double lo[CSS_GRID_TRACKS] = {0}, hi[CSS_GRID_TRACKS] = {0}, sizes[CSS_GRID_TRACKS];
  for (int i = 0; i < count; i++) {
    double minimum;
    const Style *child = &b->style[b->node[kids[i]].style_id];
    intrinsic(b, kids[i], size, font, weight, italic, 0, &minimum, &preferred[i]);
    if (!layout_automatic_minimum(child, STYLE_MIN_WIDTH)) {
      minimum = layout_limit_width(child, 0, content_width, 0);
    }
    contribution(lo, hi, items[i].x, items[i].width, minimum, preferred[i], column_gap);
  }
  if (!css_grid_resolve(&column_tracks, content_width, column_gap, lo, hi, sizes,
                        CSS_GRID_TRACKS)) {
    bundle_fatal("invalid grid column sizes");
  }
  double xs[CSS_GRID_TRACKS + 1] = {0}, ys[CSS_GRID_TRACKS + 1] = {0};
  for (unsigned i = 0; i < columns; i++) {
    xs[i + 1] = xs[i] + sizes[i] + column_gap;
  }
  memset(lo, 0, sizeof lo);
  memset(hi, 0, sizeof hi);
  LayoutMark measurement = layout_scene_mark(b);
  for (int i = 0; i < count; i++) {
    Node *child = &b->node[kids[i]];
    Style *cs = &b->style[child->style_id], saved = *cs;
    int cell = extent(xs, items[i].x, items[i].width, column_gap);
    item_width(cs, horizontal(st, cs), cell, preferred[i]);
    layout_node(b, kids[i], x + st->padding[3] + pixel(xs[items[i].x]), content_y, cell,
                color, size, font, weight, italic);
    *cs = saved;
    int margins = cs->flags & STYLE_MARGIN ? cs->margin[0] + cs->margin[2] : 0;
    contribution(lo, hi, items[i].y, items[i].height, child->h + margins,
                 child->h + margins, row_gap);
  }
  layout_scene_restore(b, measurement);
  int available_height =
      fixed_height >= 0 ? fixed_height - st->padding[0] - st->padding[2] : -1;
  if (fixed_height >= 0 && available_height < 0) {
    available_height = 0;
  }
  if (!css_grid_resolve(&row_tracks, available_height, row_gap, lo, hi, sizes,
                        CSS_GRID_TRACKS)) {
    bundle_fatal("invalid grid row sizes");
  }
  for (unsigned i = 0; i < rows; i++) {
    ys[i + 1] = ys[i] + sizes[i] + row_gap;
  }
  int top = 0;
  for (int i = 1; b->baseline_wanted && i < count; i++) {
    if (items[i].y < items[top].y ||
        (items[i].y == items[top].y && items[i].x < items[top].x)) {
      top = i;
    }
  }
  LayoutMark top_from = measurement, top_to = measurement;
  for (int i = 0; i < count; i++) {
    Node *child = &b->node[kids[i]];
    Style *cs = &b->style[child->style_id], saved = *cs;
    unsigned horizontal_alignment = horizontal(st, cs);
    int vertical = cs->align_self            ? cs->align_self
                   : st->flags & STYLE_ALIGN ? st->align
                                             : ALIGN_STRETCH;
    int cell_w = extent(xs, items[i].x, items[i].width, column_gap);
    int cell_h = extent(ys, items[i].y, items[i].height, row_gap);
    item_width(cs, horizontal_alignment, cell_w, preferred[i]);
    int margins = cs->flags & STYLE_MARGIN ? cs->margin[0] + cs->margin[2] : 0;
    if ((!(cs->flags & STYLE_HEIGHT) || cs->height_mode == STYLE_AUTO) &&
        vertical == ALIGN_STRETCH) {
      cs->flags |= STYLE_HEIGHT;
      cs->height_mode = STYLE_BORDER_PX;
      cs->height = cell_h > margins ? cell_h - margins : 0;
    } else if ((cs->flags & STYLE_HEIGHT) && cs->height_mode == STYLE_PERCENT) {
      int dm, dp;
      float ds;
      layout_elem_defaults(child->tag, &dm, &dp, &ds);
      int edges_y = layout_box_edges_y(cs, dp, 1);
      cs->height = pixel(cell_h * cs->height / 100.0) + edges_y;
      cs->height_mode = STYLE_BORDER_PX;
    }
    /* The measuring pass placed the item in the first row and left its clips there. */
    layout_clear_clips(b, kids[i]);
    LayoutMark before = layout_scene_mark(b);
    int column = pixel(xs[items[i].x]);
    int left = x + st->padding[3] +
               (st->text_direction ? content_width - column - cell_w : column);
    layout_node(b, kids[i], left, content_y + pixel(ys[items[i].y]), cell_w, color,
                size, font, weight, italic);
    *cs = saved;
    int side = horizontal_alignment == 2   ? ALIGN_CENTER
               : horizontal_alignment == 3 ? ALIGN_END
                                           : ALIGN_START;
    int dx = (cs->margin_auto & 10) || (!st->text_direction && side == ALIGN_START)
                 ? 0
                 : layout_side(b, kids[i], 0, cell_w, side, st->text_direction) -
                       (child->x - left);
    int dy = vertical == ALIGN_CENTER ? (cell_h - child->h) / 2
             : vertical == ALIGN_END  ? cell_h - child->h
                                      : 0;
    if (dx || dy) {
      layout_scene_shift(b, before, layout_scene_mark(b), dx, dy);
      layout_shift_nodes(b, kids[i], dx, dy);
    }
    if (i == top) {
      top_from = before;
      top_to = layout_scene_mark(b);
    }
  }
  if (b->baseline_wanted && count) {
    layout_set_baseline(b, node, y, kids[top], top_from, top_to, measurement);
  }
  free(preferred);
  free(items);
  free(kids);
  node->x = x;
  node->y = y;
  node->w = width;
  int dm, dp;
  float ds;
  layout_elem_defaults(node->tag, &dm, &dp, &ds);
  int padding_y = st->padding[0] + st->padding[2];
  int edges_y = layout_box_edges_y(st, dp, 0);
  node->h = layout_limit_height(st,
                                fixed_height >= 0
                                    ? fixed_height
                                    : pixel(rows ? ys[rows] - row_gap : 0) + padding_y,
                                edges_y);
  return y + node->h;
}
