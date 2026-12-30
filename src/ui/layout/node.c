#include "../effect.h"
#include "internal.h"
#include "../css/outline.h"
#include "../css/border.h"
#include "../../accessibility.h"
#include "../../platform/compat.h"
#include "../svg.h"
#include "../scroll.h"
#include "../selection.h"
#include "../tree.h"
#include "../scene3d.h"
#include <math.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  int index;
  LayoutMark from, to;
} StickyRange;

static StickyRange sticky[256];
static int nsticky;
static LayoutMark root_end;

static int layout_node_uncached(Bundle *b, int idx, int x, int y, int avail,
                                unsigned long color, float size, int font, int weight,
                                int italic);
static int containing_height;

/* Out-of-flow positioning. Absolute and fixed children are recorded while
 * their parent lays out and painted afterwards, in z-index order, so they
 * stack above in-flow siblings like a browser stacks positioned elements.
 * The containing block is the nearest positioned ancestor's box, tracked in
 * the cb_ statics while that ancestor lays out its children. */
typedef struct {
  int index, parent, owner;
  int x, y;
  int right; /* the edge of its place in the flow */
  int cb_x, cb_y, cb_w, cb_h;
  int fixed;
  int z, has_z;
  unsigned long color;
  float size;
  int font, weight, italic;
} DeferredPosition;

/* Grows as a scene positions more elements, to at most BUNDLE_MAX_NODE. Entries
 * are copied out before they are laid out, so they may move. */
static DeferredPosition *deferred;
static int ndef, deferred_size;
static int cb_x, cb_y, cb_w, cb_h, cb_owner = -1;

int layout_inset(const Style *st, int side, int extent) {
  if (st->inset_mode[side] == STYLE_AUTO) {
    return INT_MIN;
  }
  if (st->inset_mode[side] == STYLE_PERCENT) {
    return (int)((long long)extent * st->inset[side] / 100);
  }
  return st->inset[side];
}

/* Where a box stands in ROOM: the offset of its border from the left, or from the top
 * if DOWN. ALIGN is one of ALIGN_*, and TURNED exchanges start and end. */
int layout_side(const Bundle *b, int index, int down, int room, int align, int turned) {
  const Node *n = &b->node[index];
  const Style *style = &b->style[n->style_id];
  int margin, padding;
  float size;
  layout_elem_defaults(n->tag, &margin, &padding, &size);
  const int own = !!(style->flags & STYLE_MARGIN);
  const int before = own ? style->margin[down ? 0 : 3] : margin,
            after = own ? style->margin[down ? 2 : 1] : margin;
  const int spare = room - before - (down ? n->h : n->w) - after;
  return before + (align == ALIGN_CENTER              ? spare / 2
                   : (align == ALIGN_END) != !!turned ? spare
                                                      : 0);
}

/* The padding of NODE at SIDE. */
static int padding_of(const Node *n, const Style *style, int side) {
  int margin, padding;
  float size;
  layout_elem_defaults(n->tag, &margin, &padding, &size);
  return (style->flags & STYLE_PADDING) ? style->padding[side] : padding;
}

/* Without a place of its own, a positioned child of a flex or grid box stands where it
 * would as the only one there. */
static void place_alone(const Bundle *b, const DeferredPosition *d, int across,
                        int along, int *dx, int *dy) {
  if (d->parent < 0) {
    return;
  }
  const Node *n = &b->node[d->index], *outer = &b->node[d->parent];
  const Style *style = &b->style[n->style_id], *box = &b->style[outer->style_id];
  const int display = (box->flags & STYLE_DISPLAY) ? box->display : STYLE_DISPLAY_BLOCK;
  const int rtl = box->text_direction;
  int align[2] = {ALIGN_START, ALIGN_START}, turned[2] = {rtl, 0};
  if (display == STYLE_DISPLAY_FLEX) {
    const int down =
        box->direction == FLEX_COLUMN || box->direction == FLEX_COLUMN_REVERSE;
    const int justify = (box->flags & STYLE_JUSTIFY) ? box->justify : JUSTIFY_START;
    align[down] = justify == JUSTIFY_END ? ALIGN_END
                  : justify == JUSTIFY_START || justify == JUSTIFY_SPACE_BETWEEN
                      ? ALIGN_START
                      : ALIGN_CENTER;
    align[!down] = style->align_self          ? style->align_self
                   : box->flags & STYLE_ALIGN ? box->align
                                              : ALIGN_START;
    turned[down] ^=
        box->direction == FLEX_ROW_REVERSE || box->direction == FLEX_COLUMN_REVERSE;
    turned[!down] ^= box->wrap == FLEX_WRAP_REVERSE;
  } else if (display == STYLE_DISPLAY_GRID) {
    const int side = style->justify_self ? style->justify_self : box->justify_items;
    align[0] = side == 2 ? ALIGN_CENTER : side == 3 ? ALIGN_END : ALIGN_START;
    align[1] = style->align_self          ? style->align_self
               : box->flags & STYLE_ALIGN ? box->align
                                          : ALIGN_START;
  }
  /* Yoga and a grid that is the reference itself measure from the border instead of the
   * contents. */
  const int over =
      outer->yoga || (display == STYLE_DISPLAY_GRID && d->owner == d->parent);
  if (across) {
    const int left = d->x - (over ? padding_of(outer, box, 3) : 0),
              right = d->right + (over ? padding_of(outer, box, 1) : 0);
    *dx = left + layout_side(b, d->index, 0, right - left, align[0], turned[0]) - n->x;
  }
  if (along && (over || align[1] != ALIGN_START || turned[1])) {
    const int top = d->y - (over ? padding_of(outer, box, 0) : 0),
              bottom = outer->y + outer->h - css_border_width(box, 2) -
                       (over ? 0 : padding_of(outer, box, 2));
    *dy = top + layout_side(b, d->index, 1, bottom - top, align[1], turned[1]) - n->y;
  }
}

void bundle_layout_release_positions(void) {
  free(deferred);
  deferred = NULL;
  ndef = deferred_size = 0;
}

static int deferred_room(void) {
  if (ndef < deferred_size) {
    return 1;
  }
  if (deferred_size >= BUNDLE_MAX_NODE) {
    return 0;
  }
  int size = deferred_size ? 2 * deferred_size : 64;
  size = size < BUNDLE_MAX_NODE ? size : BUNDLE_MAX_NODE;
  DeferredPosition *grown = realloc(deferred, (size_t)size * sizeof *grown);
  if (!grown) {
    bundle_fatal("out of memory");
  }
  deferred = grown;
  deferred_size = size;
  return 1;
}

static void layout_deferred(Bundle *b, const DeferredPosition *d) {
  Node *n = &b->node[d->index];
  Style *st = &b->style[n->style_id];
  int cbx = d->fixed ? 0 : d->cb_x;
  int cby = d->fixed ? 0 : d->cb_y;
  int cbw = d->fixed ? b->scene.w : d->cb_w;
  int cbh;
  if (d->fixed || d->owner < 0) {
    cbh = b->scene.h;
  } else {
    Node *o = &b->node[d->owner];
    Style *os = &b->style[o->style_id];
    cbh = o->h - css_border_width(os, 0) - css_border_width(os, 2);
  }
  /* What percentages count from. */
  int wide = cbw, high = cbh;
  if (!d->fixed && d->owner >= 0) {
    const Node *o = &b->node[d->owner];
    const Style *os = &b->style[o->style_id];
    if (o->yoga) {
      wide -= padding_of(o, os, 1) + padding_of(o, os, 3);
      high -= padding_of(o, os, 0) + padding_of(o, os, 2);
    }
  }
  int left = layout_inset(st, 3, wide);
  int right = layout_inset(st, 1, wide);
  int top = layout_inset(st, 0, high);
  int bottom = layout_inset(st, 2, high);
  int dm, dp;
  float ds;
  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  int margin_r = (st->flags & STYLE_MARGIN) ? st->margin[1] : dm;
  int margin_b = (st->flags & STYLE_MARGIN) ? st->margin[2] : dm;

  int avail, x, y;
  if (left != INT_MIN) {
    x = cbx + left;
    avail = right != INT_MIN ? cbw - left - right : cbw - left;
  } else if (right != INT_MIN) {
    /* The right edge anchors the box once its width is known. */
    x = cbx;
    avail = cbw - right;
  } else {
    x = d->x;
    avail = cbw;
  }
  /* Insets reduce the space for auto sizing. An explicit percentage still
   * measures the whole containing block, just like percentage height. */
  if ((st->flags & STYLE_WIDTH) &&
      (st->width_mode == STYLE_PERCENT || st->width_mode == STYLE_CALC)) {
    avail = wide;
  }
  if (top != INT_MIN) {
    y = cby + top;
  } else if (bottom != INT_MIN || !d->fixed) {
    y = d->y;
  } else {
    y = cby;
  }

  int outer_height = containing_height;
  containing_height = high;
  Style original = *st;
  if (top != INT_MIN && bottom != INT_MIN && !(st->flags & STYLE_HEIGHT)) {
    int margin_t = (st->flags & STYLE_MARGIN) ? st->margin[0] : dm;
    int height = cbh - top - bottom - margin_t - margin_b;
    st->flags |= STYLE_HEIGHT;
    st->height_mode = STYLE_BORDER_PX;
    st->height = height > 0 ? height : 0;
  }
  /* Only two insets stretch a box of automatic width. Any other one is as
   * wide as its content, up to the space it has, and has no free space for
   * automatic margins. */
  int kind = layout_node_kind(b, n);
  if ((left == INT_MIN || right == INT_MIN) && kind == ELEM_BLOCK &&
      (!(st->flags & STYLE_WIDTH) || st->width_mode == STYLE_AUTO)) {
    int margin_l = (st->flags & STYLE_MARGIN) ? st->margin[3] : dm;
    int width = layout_fitted_width(b, d->index, avail, d->size, d->font, d->weight,
                                    d->italic) -
                margin_l - margin_r;
    st->flags |= STYLE_WIDTH;
    st->width_mode = STYLE_BORDER_PX;
    st->width = width > 0 ? width : 0;
    st->margin_auto &= ~10;
  }
  LayoutMark from = layout_scene_mark(b);
  layout_node_uncached(b, d->index, x, y, avail, d->color, d->size, d->font, d->weight,
                       d->italic);
  *st = original;
  /* What is out of the flow gives its container no baseline. */
  for (int i = from.paint; i < b->scene.npaint; i++) {
    b->scene.paint[i].line = -1;
  }
  int dx = 0, dy = 0;
  if (right != INT_MIN &&
      (left == INT_MIN || (d->owner >= 0 && !d->fixed && !(st->margin_auto & 10) &&
                           b->style[b->node[d->owner].style_id].text_direction))) {
    dx = cbx + cbw - right - margin_r - n->w - n->x;
  }
  if (top == INT_MIN && bottom != INT_MIN) {
    dy = cby + cbh - bottom - margin_b - n->h - n->y;
  }
  place_alone(b, d, left == INT_MIN && right == INT_MIN,
              top == INT_MIN && bottom == INT_MIN && !d->fixed, &dx, &dy);
  if (dx || dy) {
    layout_scene_shift(b, from, layout_scene_mark(b), dx, dy);
    layout_shift_nodes(b, d->index, dx, dy);
  }
  containing_height = outer_height;
}

/* Flex and grid containers place only their in-flow children. Their
 * positioned children are queued here, at the start of the content box, and
 * laid out by the flush that follows the container. */
static void defer_positioned(Bundle *b, const Node *n, int x, int y, int avail,
                             unsigned long color, float size, int font, int weight,
                             int italic) {
  for (int i = 0; i < n->nkids; i++) {
    int child = n->kids[i];
    if (layout_node_visible(b, child) &&
        layout_out_of_flow(&b->style[b->node[child].style_id])) {
      layout_node(b, child, x, y, avail, color, size, font, weight, italic);
    }
  }
}

/* A positioned child of one parent: either DEFERRED, still to be laid out, or
 * already in the scene at its place in the flow. */
typedef struct {
  int index, z, has_z, order, pending;
  DeferredPosition deferred;
} PositionedChild;

static int paints_after(const PositionedChild *a, const PositionedChild *b) {
  if (a->has_z != b->has_z) {
    return a->has_z;
  }
  return a->z != b->z ? a->z > b->z : a->order > b->order;
}

/* Reverse [FIRST, END) of items of SIZE bytes. */
static void reverse_items(char *items, size_t size, int first, int end) {
  char
      swap[sizeof(AppButton) > sizeof(AppPaint) ? sizeof(AppButton) : sizeof(AppPaint)];
  for (end--; first < end; first++, end--) {
    memcpy(swap, items + first * size, size);
    memcpy(items + first * size, items + end * size, size);
    memcpy(items + end * size, swap, size);
  }
}

static void move_to_end(void *items, size_t size, const int range[2], int end) {
  reverse_items(items, size, range[0], range[1]);
  reverse_items(items, size, range[1], end);
  reverse_items(items, size, range[0], end);
}

/* Where [*FROM, *TO) lies after RANGE moved behind everything up to END. */
static void moved_range(int *from, int *to, const int range[2], int end) {
  int by = *from >= range[0] && *to <= range[1] ? end - range[1]
           : *from >= range[1]                  ? range[0] - range[1]
                                                : 0;
  *from += by;
  *to += by;
}

/* Paint and hit-test what was already placed after everything up to the ends PAINT and
 * BUTTON. Its text, boxes and images stay where they are stored. */
static void raise_commands(Bundle *b, const int painted[2], const int pressed[2],
                           int paint, int button) {
  for (int i = painted[0]; i < paint; i++) {
    AppPaint *command = &b->scene.paint[i];
    if (command->kind == PaintButton) {
      int from = command->index, to = from + 1;
      moved_range(&from, &to, pressed, button);
      command->index = from;
    }
  }
  move_to_end(b->scene.paint, sizeof *b->scene.paint, painted, paint);
  move_to_end(b->scene.button, sizeof *b->scene.button, pressed, button);
  for (ScrollBox *scroll = b->scroll_boxes; scroll; scroll = scroll->next) {
    if (scroll->retained || scroll->slides) {
      LayoutContents *content = &scroll->content;
      moved_range(&content->from.paint, &content->to.paint, painted, paint);
      moved_range(&content->from.button, &content->to.button, pressed, button);
      for (int j = 0; j < scroll->paint_clips; j++) {
        int from = scroll->clips[j].index, to = from + 1;
        moved_range(&from, &to, painted, paint);
        scroll->clips[j].index = from;
      }
      for (int j = 0; j < scroll->shaped_paints; j++) {
        int from = scroll->shaped[j], to = from + 1;
        moved_range(&from, &to, painted, paint);
        scroll->shaped[j] = from;
      }
    }
  }
  for (int i = 0; i < nsticky; i++) {
    moved_range(&sticky[i].from.paint, &sticky[i].to.paint, painted, paint);
    moved_range(&sticky[i].from.button, &sticky[i].to.button, pressed, button);
  }
}

/* The same for positioned elements, above everything the scene holds. */
static void raise_range(Bundle *b, const int painted[2], const int pressed[2],
                        PositionedChild *children, int count) {
  int paint = b->scene.npaint, button = b->scene.nbutton;
  raise_commands(b, painted, pressed, paint, button);
  for (int i = 0; i < count; i++) {
    Node *n = &b->node[children[i].index];
    if (!children[i].pending) {
      moved_range(&n->painted[0], &n->painted[1], painted, paint);
      moved_range(&n->pressed[0], &n->pressed[1], pressed, button);
    }
  }
}

/* Positioned siblings paint in z-index order and then in document order, whether
 * or not they take part in the flow. */
static void flush_deferred(Bundle *b, int parent) {
  const uint16_t *kids = parent < 0 ? b->rootkids : b->node[parent].kids;
  int nkids = parent < 0 ? b->nrootkids : b->node[parent].nkids;
  int count = 0, ordered = 0;
  for (int i = 0; i < ndef; i++) {
    count += deferred[i].parent == parent;
  }
  int pending = count;
  for (int i = 0; i < nkids; i++) {
    const Style *style = &b->style[b->node[kids[i]].style_id];
    if (style->position == POSITION_RELATIVE) {
      count++;
      ordered |= style->z_index_set;
    }
  }
  if (!pending && !ordered) {
    return;
  }
  PositionedChild *children = malloc((size_t)count * sizeof *children);
  if (!children) {
    bundle_fatal("cannot retain positioned children");
  }
  count = 0;
  int kept = 0;
  for (int i = 0; i < ndef; i++) {
    if (deferred[i].parent == parent) {
      children[count++] = (PositionedChild){.index = deferred[i].index,
                                            .z = deferred[i].z,
                                            .has_z = deferred[i].has_z,
                                            .pending = 1,
                                            .deferred = deferred[i]};
    } else {
      deferred[kept++] = deferred[i];
    }
  }
  ndef = kept;
  for (int i = 0; i < nkids; i++) {
    const Style *style = &b->style[b->node[kids[i]].style_id];
    if (style->position == POSITION_RELATIVE && layout_node_visible(b, kids[i])) {
      children[count++] = (PositionedChild){.index = kids[i],
                                            .z = style->z_index,
                                            .has_z = style->z_index_set,
                                            .order = i};
    }
    for (int j = 0; j < pending; j++) {
      if (children[j].index == kids[i]) {
        children[j].order = i;
      }
    }
  }
  for (int i = 1; i < count; i++) {
    PositionedChild item = children[i];
    int j = i;
    for (; j > 0 && paints_after(&children[j - 1], &item); j--) {
      children[j] = children[j - 1];
    }
    children[j] = item;
  }
  /* A placed child stays where it is until something that belongs below it has
   * been painted above it. */
  int top = -1, raised = 0;
  for (int i = 0; i < count; i++) {
    if (children[i].pending) {
      layout_deferred(b, &children[i].deferred);
      top = b->scene.npaint + 1;
      continue;
    }
    const Node *node = &b->node[children[i].index];
    if (node->painted[0] < top) {
      /* Neighbours in the scene move together. */
      int painted[] = {node->painted[0], node->painted[1]};
      int pressed[] = {node->pressed[0], node->pressed[1]};
      for (; i + 1 < count && !children[i + 1].pending; i++) {
        node = &b->node[children[i + 1].index];
        if (node->painted[0] != painted[1] || node->pressed[0] != pressed[1]) {
          break;
        }
        painted[1] = node->painted[1];
        pressed[1] = node->pressed[1];
      }
      raise_range(b, painted, pressed, children, count);
      raised = 1;
      node = &b->node[children[i].index];
    }
    if (node->painted[1] > top) {
      top = node->painted[1];
    }
  }
  if (raised && parent >= 0 && b->node[parent].scroll) {
    ScrollBox *scroll = b->node[parent].scroll;
    scroll->retained = scroll->slides = 0;
  }
  free(children);
}

static int layout_node_inner(Bundle *b, int idx, int x, int y, int avail,
                             unsigned long inh_color, float inh_size, int inh_font,
                             int inh_weight, int inh_italic, LayoutContents *content);

/* aspect-ratio gives a box of automatic height the HEIGHT that suits its width.
 * Contents that need more still make it taller, unless its minimum says otherwise. */
static int layout_ratio_box(Bundle *b, int idx, int x, int y, int avail,
                            unsigned long color, float size, int font, int weight,
                            int italic, LayoutContents *content, int height) {
  Node *n = &b->node[idx];
  Style *st = &b->style[n->style_id], saved = *st;
  if (layout_automatic_minimum(st, STYLE_MIN_HEIGHT) && (n->nkids || n->text)) {
    LayoutMark start = layout_scene_mark(b);
    st->aspect_ratio = 0;
    layout_node_inner(b, idx, x, y, avail, color, size, font, weight, italic, content);
    *st = saved;
    height = n->h > height ? n->h : height;
    layout_scene_restore(b, start);
    layout_clear_clips(b, idx);
  }
  st->flags |= STYLE_HEIGHT;
  st->height_mode = STYLE_BORDER_PX;
  st->height = height < 0 ? 0 : height;
  /* The width is known, so the height must not decide it again. */
  st->aspect_ratio = 0;
  int bottom = layout_node_inner(b, idx, x, y, avail, color, size, font, weight, italic,
                                 content);
  *st = saved;
  return bottom;
}

/* All rows of a list box are as high as its first option. */
static int list_row(const Bundle *b, const Node *list, int line) {
  for (int i = 0; i < list->nkids; i++) {
    const Node *child = &b->node[list->kids[i]];
    int height = child->tag == UI_TAG_option ? child->h : list_row(b, child, 0);
    if (height) {
      return height;
    }
  }
  return line ? line + 1 : 0;
}

/* A new list box starts with its first choice in view. */
static void list_place(const Bundle *b, const Node *n) {
  n->scroll->placed = 1;
  if (n->select_choice >= 0) {
    const Node *choice = &b->node[n->select_choice];
    int hidden = choice->y + choice->h - n->y - n->h +
                 css_border_width(&b->style[n->style_id], 2);
    n->scroll->y = hidden > 0 ? hidden : 0;
  }
}

/* A mark beside the options shows which part of a longer list is in view. */
static void list_scroll_mark(Bundle *b, const Node *n) {
  const Style *style = &b->style[n->style_id];
  int top = css_border_width(style, 0) + 2;
  int track = n->h - top - css_border_width(style, 2) - 2;
  int total = n->h + n->scroll->max_y, thumb = total ? track * n->h / total : 0;
  thumb = thumb < 16 ? 16 : thumb;
  if (n->scroll->max_y <= 0 || track <= thumb) {
    return;
  }
  layout_add_rect(
      b,
      style->text_direction ? n->x + css_border_width(style, 3) + 4
                            : n->x + n->w - css_border_width(style, 1) - 11,
      n->y + top +
          (int)((long long)(track - thumb) * n->scroll->layout_y / n->scroll->max_y),
      7, thumb, 0x909090, 3, 0, 0);
}

/* A child of the flow. In a block written from right to left it stands on the right. */
static int flow_child(Bundle *b, const Node *n, int child, int y, int width,
                      const LayoutBox *box) {
  const LayoutMark from = layout_scene_mark(b);
  const int bottom = layout_node(b, child, box->content_x, y, width, box->color,
                                 box->size, box->font, box->weight, box->italic);
  if (b->style[n->style_id].text_direction && layout_breaks_line(b, child) &&
      !(b->style[b->node[child].style_id].margin_auto & 10)) {
    const int dx = box->content_x + layout_side(b, child, 0, width, ALIGN_START, 1) -
                   b->node[child].x;
    if (dx) {
      layout_scene_shift(b, from, layout_scene_mark(b), dx, 0);
      layout_shift_nodes(b, child, dx, 0);
    }
  }
  return bottom;
}

#include "margins.h"

/* Lays out what NODE contains in document order, from BOX's content place down: direct
 * text from START and inline elements form lines between the blocks. The builder
 * records each child's place in the text. Returns where the contents end. */
int layout_flow(Bundle *b, Node *n, size_t start, int width, LayoutBox *box) {
  if (css_is_page()) {
    return page_flow(b, n, start, width, box);
  }
  for (int i = 0; i < n->nkids; i++) {
    const Node *child = &b->node[n->kids[i]];
    if (child->inline_object && child->inline_offset) {
      continue;
    }
    if (layout_breaks_line(b, n->kids[i])) {
      box->content_y =
          layout_node_text_range(b, n, start, child->parent_text_offset, width, box);
      box->first_line_advance = 0;
      start = child->parent_text_offset;
    }
    box->content_y = flow_child(b, n, n->kids[i], box->content_y, width, box);
  }
  return layout_node_text_range(b, n, start, n->text_length, width, box);
}

static int layout_node_inner(Bundle *b, int idx, int x, int y, int avail,
                             unsigned long inh_color, float inh_size, int inh_font,
                             int inh_weight, int inh_italic, LayoutContents *content) {
  Node *n = &b->node[idx];
  Style *st = &b->style[n->style_id];
  int dm, dp;
  float ds;
  int mt, mr, mb, ml;
  int pt, pr, pb, pl;
  float size;
  int kind, fixed_h;
  int font, weight, italic;
  int has_height = (st->flags & STYLE_HEIGHT) &&
                   (st->height_mode == STYLE_PX || st->height_mode == STYLE_BORDER_PX);
  unsigned long color;
  int bx, by, bw, cx, cy, cw;
  int bgrect = -1;
  if ((n->dialog_open || n->popover_open) && b->overlay_root != idx + 1) {
    return y;
  }
  int custom_border = st->border_css.radius_set || st->border_css.style_set ||
                      st->border_css.current_color || st->border_css.shape_set ||
                      st->background_css.set;
  int radius = (st->flags & STYLE_RADIUS) ? st->radius : 0;
  int border = !custom_border && (st->flags & STYLE_BORDER) &&
                       !(st->edge_width_set || st->edge_color_set)
                   ? st->border
                   : 0;
  unsigned long border_color = (st->flags & STYLE_BORDER_COLOR) ? st->border_color : 0;

  /* The enclosing block paints inline text in its own line boxes. */
  if (layout_node_kind(b, n) == ELEM_INLINE) {
    return y;
  }

  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  if (st->flags & STYLE_MARGIN) {
    mt = st->margin[0];
    mr = st->margin[1];
    mb = st->margin[2];
    ml = st->margin[3];
  } else {
    mt = mr = mb = ml = dm;
  }
  if (st->flags & STYLE_PADDING) {
    pt = st->padding[0];
    pr = st->padding[1];
    pb = st->padding[2];
    pl = st->padding[3];
  } else {
    pt = pr = pb = pl = dp;
  }
  if (pt < 0) {
    pt = 0;
  }
  if (pr < 0) {
    pr = 0;
  }
  if (pb < 0) {
    pb = 0;
  }
  if (pl < 0) {
    pl = 0;
  }
  size = (st->flags & STYLE_SIZE) ? st->size : (ds ? ds : inh_size);
  color = (st->flags & STYLE_COLOR) ? st->color : inh_color;
  font = (st->flags & STYLE_FONT) ? st->font : inh_font;
  weight = (st->flags & STYLE_WEIGHT) ? st->weight : inh_weight;
  italic = (st->flags & STYLE_ITALIC) ? st->italic : inh_italic;
  kind = layout_node_kind(b, n);

  int edges_x = layout_box_edges_x(st, dp, 0);
  int edges_y = layout_box_edges_y(st, dp, 0);
  fixed_h = layout_resolve_height(st, edges_y);

  if (kind == ELEM_SHAPE) {
    /* As in a browser, a shape shows only inside an svg. */
    static int noted;
    if (!noted++) {
      bundle_note("an SVG shape such as <text> or <line> shows nothing outside <svg>");
    }
    return y;
  }
  if (kind == ELEM_NONE ||
      ((st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_NONE)) {
    return y;
  }
  bx = x + ml;
  by = y + mt;
  bw = layout_resolve_width(st, avail, ml + mr, edges_x);
  if (kind == ELEM_BLOCK && st->aspect_ratio > 0) {
    int width = layout_ratio_width(st, dp);
    if (width >= 0) {
      bw = layout_limit_width(st, width, avail, edges_x);
    } else if (!(st->flags & STYLE_HEIGHT) || st->height_mode == STYLE_AUTO) {
      return layout_ratio_box(b, idx, x, y, avail, inh_color, inh_size, inh_font,
                              inh_weight, inh_italic, content,
                              (int)round((bw - edges_x) / st->aspect_ratio) + edges_y);
    }
  }
  if (bw < 0) {
    bw = 0;
  }
  if (st->inline_box && !n->nkids && n->text && n->parent >= 0 &&
      (!(st->flags & STYLE_WIDTH) || st->width_mode == STYLE_AUTO)) {
    const Style *parent = &b->style[b->node[n->parent].style_id];
    if (parent->display != STYLE_DISPLAY_FLEX &&
        parent->display != STYLE_DISPLAY_GRID) {
      int width =
          layout_text_width(
              n, st, (TextFont){font, size, weight, italic, st->letter_spacing}) +
          pl + pr;
      if (width < bw) {
        bw = width;
      } else {
        int minimum =
            layout_text_minimum(
                n, st, (TextFont){font, size, weight, italic, st->letter_spacing}) +
            pl + pr;
        bw = minimum > bw ? minimum : bw;
      }
      /* A lone inline-level box still participates in the parent's line. */
      int strut =
          layout_line_height(parent, inh_size, inh_font, inh_weight, inh_italic);
      int extra = strut - layout_line_height(st, size, font, weight, italic) - pt - pb;
      if (extra > 0 && !has_height) {
        by += (extra + 1) / 2;
        mb += extra / 2;
      }
    }
  }
  int free_width = avail - ml - mr - bw;
  if (free_width > 0 && (st->margin_auto & 8)) {
    bx += (st->margin_auto & 2) ? free_width / 2 : free_width;
  }
  cx = bx + pl;
  cy = by + pt;
  cw = bw - pl - pr;
  if (cw < 0) {
    cw = 0;
  }
  /* Positioned elements, open dialogs and popovers become the containing block
   * for their descendants; the height stays unresolved until the flush knows the
   * final box. */
  if (st->position != POSITION_STATIC || st->transform_set ||
      b->overlay_root == idx + 1) {
    /* It lies inside the borders. */
    cb_x = bx + css_border_width(st, 3);
    cb_y = by + css_border_width(st, 0);
    cb_w = bw - css_border_width(st, 1) - css_border_width(st, 3);
    cb_h = -1;
    cb_owner = idx;
  }

  if (kind == ELEM_HR) {
    layout_add_rect(b, bx, by, bw, 1, 0x555555, 0, 0, 0);
    n->x = bx;
    n->y = by;
    n->w = bw;
    n->h = 1;
    return by + 1 + mb;
  }
  if (kind == ELEM_SVG) {
    n->x = bx;
    n->y = by;
    n->w = bw;
    n->h = has_height ? fixed_h : 150;
    svg_layout(b, idx, bx, by, n->w, n->h, color);
    return by + n->h + mb;
  }
  if (kind == ELEM_SCENE3D) {
    n->x = bx;
    n->y = by;
    n->w = bw;
    n->h = has_height ? fixed_h : 150;
    scene3d_layout(b, idx, bx, by, n->w, n->h);
    return by + n->h + mb;
  }
  if (kind == ELEM_OBJECT3D) {
    bundle_fatal("three elements must be inside threeCanvas");
  }
  LayoutBox box = {.x = bx,
                   .y = by,
                   .width = bw,
                   .available = avail,
                   .content_x = cx,
                   .content_y = cy,
                   .padding = {pt, pr, pb, pl},
                   .margin_bottom = mb,
                   .height = fixed_h,
                   .size = size,
                   .font = font,
                   .weight = weight,
                   .italic = italic,
                   .radius = radius,
                   .border = border,
                   .color = color,
                   .border_color = border_color};
  if (kind == ELEM_IMG) {
    return layout_image(b, idx, &box);
  }
  if (kind == ELEM_INPUT) {
    return layout_input(b, idx, &box);
  }
  if (kind == ELEM_BUTTON) {
    int bottom = layout_button(b, idx, &box);
    if (cb_owner == idx) {
      cb_w = n->w - css_border_width(st, 1) - css_border_width(st, 3);
    }
    defer_positioned(b, n, cx, cy, n->w - pl - pr, color, size, font, weight, italic);
    return bottom;
  }

  unsigned long background = (st->flags & STYLE_BG) ? st->bg
                             : n->select_rows       ? layout_list_background(color)
                                                    : STYLE_TRANSPARENT;
  if (background != STYLE_TRANSPARENT || st->shadows.count || st->background_gradient ||
      custom_border) {
    bgrect =
        layout_add_rect(b, bx, by, bw, 0, background, radius, border, border_color);
  } else if (border) {
    bgrect = layout_add_rect(b, bx, by, bw, 0, STYLE_TRANSPARENT, radius, border,
                             border_color);
  }

  if (bgrect >= 0) {
    b->scene.rect[bgrect].shadows = css_outer_shadows(st);
    b->scene.rect[bgrect].background_gradient = st->background_gradient;
  }

  content->from = layout_scene_mark(b);
  int marker_width = layout_list_marker(b, idx, cw, &box);
  box.first_line_advance = marker_width;
  if ((st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_FLEX) {
    int column = st->direction == FLEX_COLUMN || st->direction == FLEX_COLUMN_REVERSE;
    if (!n->nkids && n->text && *n->text) {
      /* A flex container's direct text is one anonymous flex item. */
      unsigned saved_flags = st->flags;
      unsigned char saved_align = st->text_align;
      int centered = column ? st->align == ALIGN_CENTER : st->justify == JUSTIFY_CENTER;
      int ended = column ? st->align == ALIGN_END : st->justify == JUSTIFY_END;
      st->flags |= STYLE_TEXT_ALIGN;
      st->text_align = centered ? TEXT_ALIGN_CENTER
                       : ended  ? TEXT_ALIGN_END
                                : TEXT_ALIGN_START;
      LayoutMark start = layout_scene_mark(b);
      int end = layout_node_text(b, n, cw, &box);
      st->flags = saved_flags;
      st->text_align = saved_align;
      n->x = bx;
      n->y = by;
      n->w = bw;
      n->h = layout_limit_height(st, has_height ? fixed_h : end - by + pb, edges_y);
      int extra = n->h - (end - by + pb);
      int middle = column ? st->justify == JUSTIFY_CENTER : st->align == ALIGN_CENTER;
      int bottom = column ? st->justify == JUSTIFY_END : st->align == ALIGN_END;
      if (st->direction == FLEX_COLUMN_REVERSE) {
        middle = middle || st->justify == JUSTIFY_SPACE_AROUND ||
                 st->justify == JUSTIFY_SPACE_EVENLY;
        bottom = !middle && !bottom;
      }
      if (extra > 0 && (middle || bottom)) {
        layout_scene_shift(b, start, layout_scene_mark(b), 0,
                           middle ? extra / 2 : extra);
      }
      if (bgrect >= 0) {
        b->scene.rect[bgrect].h = n->h;
        css_border_prepare(st, n->w, n->h, color, &b->scene.rect[bgrect].css_box);
      }
      content->to = layout_scene_mark(b);
      layout_register_gestures(b, n);
      return by + n->h + mb;
    }
    if (column) {
      layout_flex_column(b, n, st, bx, by, bw, cw, cy, color, size, font, weight,
                         italic, has_height ? fixed_h : -1);
    } else {
      layout_flex_row(b, n, st, bx, by, bw, cw, cy, color, size, font, weight, italic,
                      has_height ? fixed_h : -1);
    }
    defer_positioned(b, n, cx, cy, cw, color, size, font, weight, italic);
    n->h = layout_limit_height(st, n->h, edges_y);
    if (bgrect >= 0) {
      b->scene.rect[bgrect].h = n->h;
      css_border_prepare(st, n->w, n->h, color, &b->scene.rect[bgrect].css_box);
    }
    content->to = layout_scene_mark(b);
    layout_register_gestures(b, n);
    return by + n->h + mb;
  }

  if ((st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_GRID) {
    layout_grid(b, n, st, bx, by, bw, cw, cy, color, size, font, weight, italic,
                has_height ? fixed_h : -1);
    defer_positioned(b, n, cx, cy, cw, color, size, font, weight, italic);
    n->h = layout_limit_height(st, n->h, edges_y);
    if (bgrect >= 0) {
      b->scene.rect[bgrect].h = n->h;
      css_border_prepare(st, n->w, n->h, color, &b->scene.rect[bgrect].css_box);
    }
    content->to = layout_scene_mark(b);
    layout_register_gestures(b, n);
    return by + n->h + mb;
  }

  if (kind == ELEM_ROW) {
    int *kids = layout_items(n->nkids, sizeof *kids);
    int nk = 0;
    int slotw;
    int maxbottom = cy;
    int xcur = cx;

    for (int i = 0; i < n->nkids; i++) {
      if (layout_node_visible(b, n->kids[i]) &&
          !layout_out_of_flow(&b->style[b->node[n->kids[i]].style_id])) {
        kids[nk++] = n->kids[i];
      }
    }
    slotw = nk ? cw / nk : cw;
    if (st->text_direction) {
      xcur += cw - slotw;
    }
    for (int i = 0; i < nk; i++) {
      int bottom =
          layout_node(b, kids[i], xcur, cy, slotw, color, size, font, weight, italic);
      if (bottom > maxbottom) {
        maxbottom = bottom;
      }
      xcur += st->text_direction ? -slotw : slotw;
    }
    free(kids);
    n->x = bx;
    n->y = by;
    n->w = bw;
    n->h = has_height ? fixed_h : (maxbottom - by + pb);
    if (n->h < 0) {
      n->h = 0;
    }
    n->h = layout_limit_height(st, n->h, edges_y);
    if (bgrect >= 0) {
      b->scene.rect[bgrect].h = n->h;
      css_border_prepare(st, n->w, n->h, color, &b->scene.rect[bgrect].css_box);
    }
    content->to = layout_scene_mark(b);
    layout_register_gestures(b, n);
    return by + n->h + mb;
  }

  size_t text_start = n->select_label_length;
  if (text_start) {
    /* The label of a group is a row like its options. */
    box.content_x += LIST_LABEL_INSET;
    cy = layout_node_text_range(b, n, 0, text_start, cw - LIST_LABEL_INSET, &box) + 1;
    box.content_x -= LIST_LABEL_INSET;
  }
  box.content_y = cy;
  const int flow_top = cy;
  cy = layout_flow(b, n, text_start, cw, &box);
  if (cy == flow_top && layout_list_marked(b, idx)) {
    /* The marker of an empty item has a line. */
    cy += layout_line_height(st, size, font, weight, italic);
  }

  n->x = bx;
  n->y = by;
  n->w = bw;
  if (n->select_rows && !has_height) {
    double rows = (double)n->select_rows *
                  list_row(b, n, layout_line_height(st, size, font, weight, italic));
    fixed_h = pt + pb + (rows > 32767 ? 32767 : (int)rows);
    has_height = 1;
  }
  n->h = has_height ? fixed_h : (cy - by + pb);
  n->h = layout_limit_height(st, n->h, edges_y);
  if (n->h < 0) {
    n->h = 0;
  }
  if (st->align_content) {
    /* All lines and boxes of the block move as one. */
    const int down = layout_field_offset(st, 1, n->h - (cy - by + pb));
    layout_scene_shift(b, content->from, layout_scene_mark(b), 0, down);
    for (int i = 0; down && i < n->nkids; i++) {
      layout_shift_nodes(b, n->kids[i], 0, down);
    }
  }
  if (bgrect >= 0) {
    b->scene.rect[bgrect].h = n->h;
    css_border_prepare(st, n->w, n->h, color, &b->scene.rect[bgrect].css_box);
  }
  content->to = layout_scene_mark(b);
  layout_register_gestures(b, n);
  return by + n->h + mb;
}

/* Direct text interleaved with elements forms anonymous flex items. Keep
 * them out of the retained tree so selectors and events see only elements. */
static void flex_text_items(Bundle *b, Node *parent, const Style *style,
                            const uint16_t *children, int count) {
  size_t start = 0;
  parent->nkids = 0;
  for (int i = 0; i <= count; i++) {
    if (i < count && layout_line_break(&b->node[children[i]])) {
      continue;
    }
    size_t from = start;
    char *text = layout_text_piece(b, parent, i < count ? children[i] : -1, &start);
    if (text && (b->nnode >= BUNDLE_MAX_NODE || b->nstyle >= BUNDLE_MAX_STYLE)) {
      bundle_leave_out(b);
      free(text);
      text = NULL;
    }
    if (text) {
      app_room(&b->scene, APP_ROOM_NODE, b->nnode + 1);
      app_room(&b->scene, APP_ROOM_STYLE, b->nstyle + 1);
      int id = b->nnode++;
      Node *item = &b->node[id];
      *item = (Node){.tag = UI_TAG_div,
                     .parent = parent - b->node,
                     .style_id = b->nstyle++,
                     .event = 0xffff,
                     .context_event = 0xffff,
                     .pinch_event = 0xffff,
                     .pointer_event = {0xffff},
                     .drag_event = 0xffff,
                     .drop_event = 0xffff,
                     .text = text,
                     .parent_text_offset = from,
                     .text_length = strlen(text)};
      b->style[item->style_id] =
          (Style){.html = 1,
                  .flags = style->flags & (STYLE_LINE_HEIGHT | STYLE_LETTER_SPACING |
                                           STYLE_TEXT_ALIGN),
                  .line_height = style->line_height,
                  .line_height_relative = style->line_height_relative,
                  .letter_spacing = style->letter_spacing,
                  .text_align = style->text_align,
                  .white_space = style->white_space,
                  .overflow_wrap = style->overflow_wrap,
                  .word_break = style->word_break,
                  .balanced = style->balanced,
                  .decoration = style->decoration,
                  .decoration_color = style->decoration_color,
                  .decoration_set = style->decoration_set,
                  .decoration_color_set = style->decoration_color_set,
                  .text_transform = style->text_transform};
      parent->kids[parent->nkids++] = id;
    }
    if (i < count) {
      parent->kids[parent->nkids++] = children[i];
    }
  }
}

static int containing_height = -1;

/* Opens what the finished picture of N goes through: its opacity and its way to blend,
 * and inside them each function of its filter, the last one outermost. */
static int open_groups(Bundle *b, const Node *n, const Style *style) {
  static AppEffect blends[BLEND_PLUS_LIGHTER + 1];
  int groups = 0, faded = style->opacity_set && (style->opacity < 1 || n->ahead);
  if (faded || style->blend || style->isolated) {
    layout_paint(b, PaintOpacityBegin,
                 style->opacity_set ? (int)(style->opacity * 65535 + 0.5f) : 65535);
    if (style->blend) {
      AppEffect *blend = &blends[style->blend];
      *blend = (AppEffect){.kind = EFFECT_BLEND, .value = {style->blend}};
      b->scene.paint[b->scene.npaint - 1].effect = blend;
    }
    groups++;
  }
  for (int i = style->filter ? style->filter->count : 0; i > 0; i--) {
    layout_paint(b, PaintOpacityBegin, 65535);
    b->scene.paint[b->scene.npaint - 1].effect = &style->filter->step[i - 1];
    groups++;
  }
  return groups;
}

static int layout_node_uncached(Bundle *b, int idx, int x, int y, int avail,
                                unsigned long color, float size, int font, int weight,
                                int italic) {
  Node *n = &b->node[idx];
  n->has_baseline = 0;
  int kind = layout_node_kind(b, n);
  Style *style = &b->style[n->style_id];
  short saved_padding[4];
  memcpy(saved_padding, style->padding, sizeof saved_padding);
  unsigned saved_flags = style->flags;
  int saved_height = style->height;
  unsigned char saved_height_mode = style->height_mode;
  if (n->select_rows) {
    const Style *parent =
        n->parent >= 0 ? &b->style[b->node[n->parent].style_id] : NULL;
    if ((!(style->flags & STYLE_WIDTH) || style->width_mode == STYLE_AUTO) &&
        !(parent && (parent->display == STYLE_DISPLAY_FLEX ||
                     parent->display == STYLE_DISPLAY_GRID))) {
      avail = layout_fitted_width(b, idx, avail, size, font, weight, italic);
    }
    style->padding[style->text_direction ? 3 : 1] += CONTROL_GUTTER;
  }
  /* The layout routines use padding as the distance from the outer box
   * to its content. Include used borders while resolving this box. */
  int dm, dp;
  float ds;
  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  if (style->edge_width_set || style->border_css.style_set ||
      (style->flags & STYLE_BORDER)) {
    int unset = style->html || (style->flags & STYLE_PADDING) ? 0 : dp;
    for (int i = 0; i < 4; i++) {
      int inset = style->padding[i] + unset + css_border_width(style, i);
      style->padding[i] = inset > 32767 ? 32767 : inset;
    }
    style->flags |= STYLE_PADDING;
  }
  int saved_cb_x = cb_x, saved_cb_y = cb_y, saved_cb_w = cb_w, saved_cb_h = cb_h,
      saved_cb_owner = cb_owner;
  int parent_height = b->overlay_root == idx + 1 ? b->scene.h : containing_height,
      outer_height = containing_height,
      percent = (style->flags & STYLE_HEIGHT) && style->height_mode == STYLE_PERCENT;
  int padding_y = (style->flags & STYLE_PADDING)
                      ? (style->padding[0] > 0 ? style->padding[0] : 0) +
                            (style->padding[2] > 0 ? style->padding[2] : 0)
                      : dp * 2;
  int edges_y = layout_box_edges_y(style, dp, 0);
  if (percent && parent_height >= 0) {
    style->height_mode = STYLE_BORDER_PX;
    style->height = layout_limit_height(
        style, (int)((long long)parent_height * saved_height / 100) + edges_y, edges_y);
  }
  if ((style->flags & STYLE_HEIGHT) &&
      (style->height_mode == STYLE_PX || style->height_mode == STYLE_BORDER_PX)) {
    int height =
        layout_limit_height(style, layout_resolve_height(style, edges_y), edges_y);
    containing_height = height > padding_y ? height - padding_y : 0;
  } else {
    containing_height = -1;
  }
  /* The transform maps the whole element, including its opacity group. */
  n->transformed = 0;
  n->outer_shape_count = 0;
  LayoutMark transform_from = layout_scene_mark(b);
  int transform_paint = -1;
  if (layout_node_visible(b, idx) && ui_layout_transform_reserve(b, idx)) {
    transform_paint = b->scene.npaint;
    layout_paint(b, PaintTransformBegin, 0);
  }
  const int groups = layout_node_visible(b, idx) ? open_groups(b, n, style) : 0;
  const int first_paint = b->scene.npaint;
  int hit = -1;
  if ((n->event != 0xffff || n->pointer_event[0] != 0xffff ||
       n->pinch_event != 0xffff || n->context_event != 0xffff || ui_node_web_link(n) ||
       n->select_rows || n->select_listed || n->opener) &&
      kind != ELEM_NONE && kind != ELEM_BUTTON && kind != ELEM_INPUT &&
      kind != ELEM_SHAPE && kind != ELEM_OBJECT3D && kind != ELEM_INLINE &&
      layout_node_visible(b, idx)) {
    /* The surface sits behind its descendants in hit order. It paints
     * nothing and does not turn a container into a keyboard button. */
    hit = b->scene.nbutton;
    layout_add_button(b, 0, 0, 0, 0, 0, NULL, n->event, idx,
                      n->select_rows || n->select_listed ? 11 : 9, 0, 0, 0, 0, 0, 0, 0);
  }
  LayoutMark all_from = layout_scene_mark(b);
  LayoutContents content = {layout_scene_mark(b), layout_scene_mark(b)};
  LayoutMark self_from = content.from;
  int border_paint = b->scene.npaint;
  uint16_t *original = n->kids;
  int count = n->nkids, first = b->nnode;
  char *text = n->text;
  size_t text_length = n->text_length;
  int mixed = layout_text_parted(n, style);
  if (mixed) {
    /* Text can come before, between and after the children. */
    n->kids = layout_items(2 * count + 1, sizeof *n->kids);
    flex_text_items(b, n, style, original, count);
    n->text = "";
    n->text_length = 0;
  }
  int bottom = layout_node_inner(b, idx, x, y, avail, color, size, font, weight, italic,
                                 &content);
  if (mixed) {
    free(n->kids);
    n->kids = original;
    n->nkids = count;
    n->text = text;
    n->text_length = text_length;
    while (b->nnode > first) {
      free(b->node[--b->nnode].text);
      b->nstyle--;
    }
  }
  if ((style->border_css.radius_set || style->border_css.style_set ||
       style->border_css.current_color || style->border_css.shape_set ||
       style->background_css.set ||
       css_outer_shadows(style).count < style->shadows.count) &&
      border_paint < b->scene.npaint) {
    AppPaint command = b->scene.paint[border_paint];
    if (command.kind == PaintRect) {
      AppRect *face = &b->scene.rect[command.index];
      face->background_gradient = style->background_gradient;
      css_border_prepare(style, face->w, face->h,
                         (style->flags & STYLE_COLOR) ? style->color : color,
                         &face->css_box);
    } else if (command.kind == PaintButton) {
      AppButton *face = &b->scene.button[command.index];
      face->background_gradient = style->background_gradient;
      css_border_prepare(style, face->w, face->h,
                         (style->flags & STYLE_COLOR) ? style->color : color,
                         &face->css_box);
    }
  }
  containing_height = outer_height;
  memcpy(style->padding, saved_padding, sizeof style->padding);
  style->flags =
      (style->flags & ~(unsigned)STYLE_PADDING) | (saved_flags & STYLE_PADDING);
  if (percent) {
    style->height_mode = saved_height_mode;
    style->height = saved_height;
  }
  if (style->position == POSITION_STICKY && layout_node_visible(b, idx)) {
    if (nsticky == (int)(sizeof sticky / sizeof *sticky)) {
      bundle_fatal("too many sticky elements");
    }
    sticky[nsticky++] = (StickyRange){idx, self_from, layout_scene_mark(b)};
  }
  /* position:relative shifts the painted box without moving the flow. */
  if (style->position == POSITION_RELATIVE && layout_node_visible(b, idx)) {
    int dx = 0, dy = 0;
    int left = layout_inset(style, 3, saved_cb_w);
    int right = layout_inset(style, 1, saved_cb_w);
    int top = layout_inset(style, 0, saved_cb_h >= 0 ? saved_cb_h : 0);
    int rel_bottom = layout_inset(style, 2, saved_cb_h >= 0 ? saved_cb_h : 0);
    if (left != INT_MIN) {
      dx = left;
    } else if (right != INT_MIN) {
      dx = -right;
    }
    if (top != INT_MIN) {
      dy = top;
    } else if (rel_bottom != INT_MIN) {
      dy = -rel_bottom;
    }
    if (dx || dy) {
      layout_scene_shift(b, self_from, layout_scene_mark(b), dx, dy);
      layout_shift_nodes(b, idx, dx, dy);
      /* Absolute children of this element resolve against its shifted box. */
      for (int i = 0; i < ndef; i++) {
        if (deferred[i].parent == idx) {
          deferred[i].x += dx;
          deferred[i].right += dx;
          deferred[i].y += dy;
        }
        if (deferred[i].owner == idx) {
          deferred[i].cb_x += dx;
          deferred[i].cb_y += dy;
        }
      }
    }
  }
  if (n->select_rows && n->scroll && !n->scroll->placed) {
    list_place(b, n);
  }
  layout_scroll_contents(b, idx, content);
  if (n->select_rows && n->scroll) {
    list_scroll_mark(b, n);
  }
  /* Children recorded while this subtree laid out paint above it now. */
  flush_deferred(b, idx);
  if (style->visibility == VISIBILITY_HIDDEN) {
    /* Remove the opening group markers along with the hidden contents. */
    layout_scene_restore(b, transform_from);
    cb_x = saved_cb_x;
    cb_y = saved_cb_y;
    cb_w = saved_cb_w;
    cb_h = saved_cb_h;
    cb_owner = saved_cb_owner;
    return bottom;
  }
  if ((style->overflow_x != OVERFLOW_VISIBLE ||
       style->overflow_y != OVERFLOW_VISIBLE) &&
      layout_node_visible(b, idx)) {
    /* An element's own background, border and shadow remain outside its
     * content clip. Descendant paint commands keep any narrower clip. */
    int first_content = first_paint;
    if (first_paint < b->scene.npaint &&
        ((kind == ELEM_BUTTON && b->scene.paint[first_paint].kind == PaintButton) ||
         (b->scene.paint[first_paint].kind == PaintRect &&
          (((style->flags & STYLE_BG) && style->bg != STYLE_TRANSPARENT) ||
           style->shadows.count || style->border || style->background_gradient)))) {
      first_content++;
    }
    layout_clip_contents(b, idx, first_content);
  }
  if (!(style->border_css.radius_set || style->border_css.style_set ||
        style->border_css.current_color || style->border_css.shape_set ||
        style->background_css.set) &&
      (style->edge_width_set || style->edge_color_set)) {
    for (int side = 0; side < 4; side++) {
      unsigned bit = 1u << side;
      int width = style->edge_width_set & bit     ? style->edge_width[side]
                  : (style->flags & STYLE_BORDER) ? style->border
                                                  : 0;
      unsigned long edge_color = style->edge_color_set & bit ? style->edge_color[side]
                                 : (style->flags & STYLE_BORDER_COLOR)
                                     ? style->border_color
                                 : (style->flags & STYLE_COLOR) ? style->color
                                                                : color;
      if (width <= 0 || edge_color == STYLE_TRANSPARENT) {
        continue;
      }
      if (side == 0 || side == 2) {
        if (width > n->h) {
          width = n->h;
        }
        layout_add_rect(b, n->x, side == 0 ? n->y : n->y + n->h - width, n->w, width,
                        edge_color, 0, 0, 0);
      } else {
        if (width > n->w) {
          width = n->w;
        }
        layout_add_rect(b, side == 3 ? n->x : n->x + n->w - width, n->y, width, n->h,
                        edge_color, 0, 0, 0);
      }
    }
  }
  if (hit >= 0) {
    AppButton *surface = &b->scene.button[hit];
    surface->x = n->x;
    surface->y = n->y;
    surface->w = n->w;
    surface->h = n->h;
  }
  AppRect outline;
  if (layout_node_visible(b, idx) &&
      css_outline_prepare(style, n->w, n->h,
                          (style->flags & STYLE_COLOR) ? style->color : color,
                          &outline)) {
    int rect = layout_add_rect(b, n->x + outline.x, n->y + outline.y, outline.w,
                               outline.h, STYLE_TRANSPARENT, 0, 0, 0);
    if (rect >= 0) {
      outline.x += n->x;
      outline.y += n->y;
      b->scene.rect[rect] = outline;
    }
  }
  /* The clip applies in the element's own space and the transform maps the
   * whole clipped group, so both run over the finished command range. */
  if (layout_node_visible(b, idx)) {
    ui_layout_clip_path(b, idx, first_paint, b->scene.npaint, all_from);
  }
  if (b->scene.npaint == first_paint) {
    b->scene.npaint -= groups;
  } else {
    for (int i = 0; i < groups; i++) {
      layout_paint(b, PaintOpacityEnd, 0);
    }
  }
  if (transform_paint >= 0 && b->scene.npaint == transform_paint + 1) {
    b->scene.npaint--;
    transform_paint = -1;
  }
  if (layout_node_visible(b, idx)) {
    ui_layout_transform(b, idx, transform_paint, transform_from);
  }
  cb_x = saved_cb_x;
  cb_y = saved_cb_y;
  cb_w = saved_cb_w;
  cb_h = saved_cb_h;
  cb_owner = saved_cb_owner;
  return bottom;
}

typedef struct {
  int x, y, w, h, clipped, baseline;
  AppClip clip;
  unsigned char shape_count, transformed, outer_shape_count, has_baseline;
  AppShape shape, outer_shape;
  float transform[6];
  int scrolling, sx, sy, begin_x, max_x, max_y;
  long long list_ordinal;
  float text_fit;
} CachedGeometry;

typedef struct {
  int width, height, font, weight, italic, joined, baseline;
  float size;
  unsigned long color;
} LayoutKey;

struct LayoutCache {
  LayoutKey key;
  LayoutMark count;
  int x, y, bottom;
  int nodes, anchored;
  CachedGeometry *geometry;
  AppText *text;
  AppButton *buttons;
  AppRect *rects;
  AppImage *images;
  AppPaint *paint;
  char **lines;
  int *text_line, *button_line;
  Style styles[];
};

void bundle_layout_cache_free(struct LayoutCache *cache) {
  if (!cache) {
    return;
  }
  for (int i = 0; i < cache->count.lines; i++) {
    free(cache->lines[i]);
  }
  free(cache->lines);
  free(cache->geometry);
  free(cache->text);
  free(cache->buttons);
  free(cache->rects);
  free(cache->images);
  free(cache->paint);
  free(cache->text_line);
  free(cache->button_line);
  free(cache);
}

int bundle_layout_cache_rebase(struct LayoutCache *cache, int first_node, int end_node,
                               size_t first_event, size_t end_event, int node_offset,
                               int event_offset) {
  if (!cache) {
    return 1;
  }
  for (int i = 0; i < cache->count.button; i++) {
    const AppButton *button = &cache->buttons[i];
    if ((button->kind != 0 && button->kind != 9) || button->arg < first_node ||
        button->arg >= end_node ||
        (button->event != 0xffff &&
         ((size_t)button->event < first_event || (size_t)button->event >= end_event))) {
      return 0;
    }
  }
  for (int i = 0; i < cache->count.button; i++) {
    AppButton *button = &cache->buttons[i];
    button->arg += node_offset;
    if (button->event != 0xffff) {
      button->event += event_offset;
    }
  }
  return 1;
}

static void *copy_layout(const void *items, size_t count, size_t size) {
  if (!count) {
    return NULL;
  }
  void *copy = malloc(count * size);
  if (!copy) {
    bundle_fatal("cannot retain layout");
  }
  return memcpy(copy, items, count * size);
}

static int existing_line(const Bundle *b, const char *text, LayoutMark from) {
  if (!text) {
    return -1;
  }
  for (int i = from.lines; i < b->nlines; i++) {
    if (b->linepool[i] == text) {
      return i - from.lines;
    }
  }
  return -2;
}

static struct LayoutCache *save_layout(const Bundle *b, int index, const LayoutKey *key,
                                       LayoutMark from, int x, int y, int bottom) {
  int nodes = b->node[index].retained_end - index;
  struct LayoutCache *cache = calloc(1, sizeof *cache + (size_t)nodes * sizeof(Style));
  if (!cache) {
    bundle_fatal("cannot retain layout");
  }
  LayoutMark to = layout_scene_mark(b);
  LayoutMark count = {to.text - from.text,     to.rect - from.rect,
                      to.button - from.button, to.image - from.image,
                      to.paint - from.paint,   to.lines - from.lines};
  static int text_line[MAX_TEXT], button_line[MAX_BUTTON];
  for (int i = 0; i < count.text; i++) {
    text_line[i] = existing_line(b, b->scene.text[from.text + i].text, from);
    if (text_line[i] == -2) {
      free(cache);
      return NULL;
    }
  }
  for (int i = 0; i < count.button; i++) {
    button_line[i] = existing_line(b, b->scene.button[from.button + i].label, from);
    if (button_line[i] == -2) {
      free(cache);
      return NULL;
    }
  }
  cache->key = *key;
  cache->count = count;
  cache->x = x;
  cache->y = y;
  cache->bottom = bottom;
  cache->nodes = nodes;
  cache->geometry = calloc((size_t)cache->nodes, sizeof *cache->geometry);
  if (!cache->geometry) {
    bundle_fatal("cannot retain element boxes");
  }
  for (int i = 0; i < cache->nodes; i++) {
    const Node *node = &b->node[index + i];
    const ScrollBox *scroll = node->scroll;
    /* A normal flow subtree moves as a unit. A fixed or deferred child
     * can belong to another containing block, a scrollport has its own
     * ranges, and hidden boxes have no position to translate. */
    const Style *style = &b->style[node->style_id];
    int scrollport = scroll && (node->nkids || scroll->max_x || scroll->max_y ||
                                style->overflow_x >= OVERFLOW_AUTO ||
                                style->overflow_y >= OVERFLOW_AUTO);
    if (scrollport || layout_out_of_flow(style) || node->transformed ||
        ((style->flags & STYLE_DISPLAY) && style->display == STYLE_DISPLAY_NONE)) {
      cache->anchored = 1;
    }
    cache->geometry[i] =
        (CachedGeometry){.x = node->x,
                         .list_ordinal = layout_list_ordinal(b, index + i),
                         .text_fit = b->node[index + i].text_fit,
                         .y = node->y,
                         .w = node->w,
                         .h = node->h,
                         .baseline = node->baseline,
                         .has_baseline = node->has_baseline,
                         .clipped = node->clipped,
                         .clip = node->clip,
                         .shape_count = node->shape_count,
                         .transformed = node->transformed,
                         .outer_shape_count = node->outer_shape_count,
                         .shape = node->shape,
                         .outer_shape = node->outer_shape,
                         .scrolling = scroll != NULL,
                         .sx = scroll ? scroll->x : 0,
                         .sy = scroll ? scroll->y : 0,
                         .begin_x = scroll ? scroll->begin_x : 0,
                         .max_x = scroll ? scroll->max_x : 0,
                         .max_y = scroll ? scroll->max_y : 0};
    memcpy(&cache->styles[i], style, sizeof *style);
    memcpy(cache->geometry[i].transform, node->transform, sizeof node->transform);
  }
  cache->text =
      copy_layout(b->scene.text + from.text, (size_t)count.text, sizeof *cache->text);
  cache->buttons = copy_layout(b->scene.button + from.button, (size_t)count.button,
                               sizeof *cache->buttons);
  cache->rects =
      copy_layout(b->scene.rect + from.rect, (size_t)count.rect, sizeof *cache->rects);
  cache->images = copy_layout(b->scene.image + from.image, (size_t)count.image,
                              sizeof *cache->images);
  cache->paint = copy_layout(b->scene.paint + from.paint, (size_t)count.paint,
                             sizeof *cache->paint);
  cache->lines =
      copy_layout(b->linepool + from.lines, (size_t)count.lines, sizeof *cache->lines);
  cache->text_line =
      copy_layout(text_line, (size_t)count.text, sizeof *cache->text_line);
  cache->button_line =
      copy_layout(button_line, (size_t)count.button, sizeof *cache->button_line);
  int bases[] = {from.rect, from.text, from.button, from.image};
  for (int i = 0; i < count.paint; i++) {
    AppPaint *command = &cache->paint[i];
    if (command->kind < PaintBackdrop) {
      command->index -= bases[command->kind];
    } else if (app_transform_group(command)) {
      command->index -= index;
    }
  }
  for (int i = 0; i < count.lines; i++) {
    cache->lines[i] = strdup(cache->lines[i]);
    if (!cache->lines[i]) {
      bundle_fatal("cannot retain layout text");
    }
  }
  return cache;
}

static int layout_matches(const Bundle *b, int index, const LayoutKey *key,
                          const struct LayoutCache *cache) {
  const LayoutKey *old = &cache->key;
  if (old->width != key->width || old->height != key->height ||
      old->size != key->size || old->font != key->font || old->weight != key->weight ||
      old->italic != key->italic || old->color != key->color ||
      old->joined != key->joined || old->baseline != key->baseline ||
      cache->nodes != b->node[index].retained_end - index) {
    return 0;
  }
  /* Retained rows normally have adjacent style slots. Check one span at
   * a time, keeping the boxes packed for the subsequent geometry restore.
   * A shared or nonadjacent slot starts another span. */
  int start = 0;
  for (int i = 0; i < cache->nodes; i++) {
    const Node *node = &b->node[index + i];
    const ScrollBox *scroll = node->scroll;
    const CachedGeometry *box = &cache->geometry[i];
    if (box->scrolling != (scroll != NULL) ||
        box->list_ordinal != layout_list_ordinal(b, index + i) ||
        box->text_fit != node->text_fit ||
        (scroll && (box->sx != scroll->x || box->sy != scroll->y ||
                    box->begin_x != scroll->begin_x))) {
      return 0;
    }
    if (i + 1 == cache->nodes || node[1].style_id != node->style_id + 1) {
      const Style *styles = &b->style[b->node[index + start].style_id];
      if (memcmp(cache->styles + start, styles,
                 (size_t)(i + 1 - start) * sizeof *styles)) {
        return 0;
      }
      start = i + 1;
    }
  }
  return 1;
}

static void restore_layout(Bundle *b, int index, const struct LayoutCache *cache) {
  LayoutMark from = layout_scene_mark(b), count = cache->count;
  if (count.rect > MAX_RECT - from.rect || count.text > MAX_TEXT - from.text ||
      count.button > MAX_BUTTON - from.button || count.image > MAX_IMAGE - from.image ||
      count.paint > MAX_PAINT - from.paint ||
      count.lines > MAX_TEXT + MAX_BUTTON - from.lines) {
    bundle_fatal("retained layout exceeds scene capacity");
  }
  App *scene = &b->scene;
  app_room(scene, APP_ROOM_RECT, from.rect + count.rect);
  app_room(scene, APP_ROOM_TEXT, from.text + count.text);
  app_room(scene, APP_ROOM_BUTTON, from.button + count.button);
  app_room(scene, APP_ROOM_IMAGE, from.image + count.image);
  app_room(scene, APP_ROOM_PAINT, from.paint + count.paint);
  app_room(scene, APP_ROOM_LINE, from.lines + count.lines);
  for (int i = 0; i < cache->nodes; i++) {
    Node *node = &b->node[index + i];
    const CachedGeometry *box = &cache->geometry[i];
    node->x = box->x;
    node->y = box->y;
    node->w = box->w;
    node->h = box->h;
    node->baseline = box->baseline;
    node->has_baseline = box->has_baseline;
    node->clipped = box->clipped;
    if (box->clipped) {
      node->clip = box->clip;
    }
    node->shape_count = box->shape_count;
    if (box->shape_count) {
      node->shape = box->shape;
    }
    node->transformed = box->transformed;
    node->outer_shape_count = box->outer_shape_count;
    node->outer_shape = box->outer_shape;
    memcpy(node->transform, box->transform, sizeof node->transform);
    if (node->scroll) {
      node->scroll->max_x = box->max_x;
      node->scroll->max_y = box->max_y;
      node->scroll->layout_x = box->sx < 0            ? 0
                               : box->sx > box->max_x ? box->max_x
                                                      : box->sx;
      node->scroll->layout_y = box->sy < 0            ? 0
                               : box->sy > box->max_y ? box->max_y
                                                      : box->sy;
    }
  }
  for (int i = 0; i < count.lines; i++) {
    b->linepool[b->nlines] = strdup(cache->lines[i]);
    if (!b->linepool[b->nlines]) {
      bundle_fatal("cannot restore layout line");
    }
    b->nlines++;
  }
  for (int i = 0; i < count.text; i++) {
    AppText text = cache->text[i];
    int line = cache->text_line[i];
    text.text = line >= 0 ? b->linepool[from.lines + line] : NULL;
    b->scene.text[b->scene.ntext++] = text;
  }
  for (int i = 0; i < count.button; i++) {
    AppButton button = cache->buttons[i];
    int line = cache->button_line[i];
    button.label = line >= 0 ? b->linepool[from.lines + line] : NULL;
    b->scene.button[b->scene.nbutton++] = button;
  }
  if (count.rect) {
    memcpy(b->scene.rect + from.rect, cache->rects,
           (size_t)count.rect * sizeof *cache->rects);
    b->scene.nrect += count.rect;
  }
  if (count.image) {
    memcpy(b->scene.image + from.image, cache->images,
           (size_t)count.image * sizeof *cache->images);
    b->scene.nimage += count.image;
  }
  int bases[] = {from.rect, from.text, from.button, from.image};
  for (int i = 0; i < count.paint; i++) {
    AppPaint command = cache->paint[i];
    if (command.kind < PaintBackdrop) {
      command.index += bases[command.kind];
    } else if (app_transform_group(&command)) {
      command.index += index;
    }
    b->scene.paint[b->scene.npaint++] = command;
  }
}

static int layout_in_flow(Bundle *b, int index, int x, int y, int avail,
                          unsigned long color, float size, int font, int weight,
                          int italic);

int layout_node(Bundle *b, int index, int x, int y, int avail, unsigned long color,
                float size, int font, int weight, int italic) {
  Node *node = &b->node[index];
  const Style *style = &b->style[node->style_id];
  /* The overlay pass places its root explicitly. Positioned descendants still
   * need their own containing block, insets and stacking order. */
  if (layout_out_of_flow(style) && layout_node_visible(b, index) &&
      b->overlay_root != index + 1) {
    /* Keep the element out of the parent flow; its parent paints it after
     * its in-flow content, ordered by z-index. */
    if (deferred_room()) {
      deferred[ndef++] = (DeferredPosition){.index = index,
                                            .parent = node->parent,
                                            .owner = cb_owner,
                                            .x = x,
                                            .y = y,
                                            .right = x + avail,
                                            .cb_x = cb_x,
                                            .cb_y = cb_y,
                                            .cb_w = cb_w,
                                            .cb_h = cb_h,
                                            .fixed = style->position == POSITION_FIXED,
                                            .z = style->z_index,
                                            .has_z = style->z_index_set,
                                            .color = color,
                                            .size = size,
                                            .font = font,
                                            .weight = weight,
                                            .italic = italic};
    }
    return y;
  }
  node->painted[0] = b->scene.npaint;
  node->pressed[0] = b->scene.nbutton;
  int bottom = layout_in_flow(b, index, x, y, avail, color, size, font, weight, italic);
  node->painted[1] = b->scene.npaint;
  node->pressed[1] = b->scene.nbutton;
  return bottom;
}

static int layout_in_flow(Bundle *b, int index, int x, int y, int avail,
                          unsigned long color, float size, int font, int weight,
                          int italic) {
  Node *node = &b->node[index];
  if (!node->retained_end || ui_selection_touches(b, index) || b->overlay_root ||
      b->modal_root || node->sticky_within) {
    return layout_node_uncached(b, index, x, y, avail, color, size, font, weight,
                                italic);
  }
  const LayoutKey key = {.width = avail,
                         .height = containing_height,
                         .font = font,
                         .weight = weight,
                         .italic = italic,
                         .joined = margins_joined(b, index),
                         .baseline = b->baseline_wanted,
                         .size = size,
                         .color = color};
  struct LayoutCache *cache = node->layout_cache;
  if (cache && (!cache->anchored || (cache->x == x && cache->y == y)) &&
      layout_matches(b, index, &key, cache)) {
    LayoutMark from = layout_scene_mark(b);
    restore_layout(b, index, cache);
    /* Keep the saved origin immutable. Repeated forward and reverse moves
     * always start from the same boxes, before the parent clips them. */
    int dx = x - cache->x, dy = y - cache->y;
    if (dx || dy) {
      layout_scene_shift(b, from, layout_scene_mark(b), dx, dy);
      layout_shift_nodes(b, index, dx, dy);
    }
    return cache->bottom + dy;
  }
  bundle_layout_cache_free(cache);
  node->layout_cache = NULL;
  LayoutMark from = layout_scene_mark(b);
  const unsigned left_out = b->left_out;
  int bottom =
      layout_node_uncached(b, index, x, y, avail, color, size, font, weight, italic);
  /* Text that a full view left out may have room the next time. */
  if (b->left_out == left_out) {
    node->layout_cache = save_layout(b, index, &key, from, x, y, bottom);
  }
  return bottom;
}

/* A transparent HTML root propagates the body's background to the canvas,
 * including the part below a short document. */
static unsigned long html_canvas_color(const Bundle *b, const Node *root) {
  const Style *style = &b->style[root->style_id];
  unsigned long initial = layout_page_background(style);
  if (root->tag == UI_TAG_html && !style->background_gradient &&
      (!(style->flags & STYLE_BG) || style->bg == STYLE_TRANSPARENT)) {
    for (int i = 0; i < root->nkids; i++) {
      const Node *child = &b->node[root->kids[i]];
      if (child->tag == UI_TAG_body) {
        style = &b->style[child->style_id];
        break;
      }
    }
  }
  return (style->flags & STYLE_BG) && style->bg != STYLE_TRANSPARENT ? style->bg
                                                                     : initial;
}

static int scrollport(const Bundle *b, int index) {
  for (int at = b->node[index].parent; at >= 0; at = b->node[at].parent) {
    if (b->node[at].scroll) {
      return at;
    }
  }
  return -1;
}

int layout_sticky(const Bundle *b, int container) {
  for (int i = 0; i < nsticky; i++) {
    if (scrollport(b, sticky[i].index) == container) {
      return 1;
    }
  }
  return 0;
}

static const Node *next_sticky(const Bundle *b, int at) {
  int parent = b->node[sticky[at].index].parent;
  while (++at < nsticky) {
    if (b->node[sticky[at].index].parent == parent) {
      return &b->node[sticky[at].index];
    }
  }
  return NULL;
}

/* React Native's ScrollViewStickyHeader.js with `inverted`. A header that is not in the
 * first viewport stays at the bottom edge from where it comes in, and lets go one
 * header before the next. */
static int stick_below(const Bundle *b, int container, const Node *n,
                       const Node *next) {
  const ScrollBox *scroll = container < 0 ? NULL : b->node[container].scroll;
  if (!scroll) {
    return 0;
  }
  AppClip view = layout_content_clip(b, container);
  int offset = scroll->layout_y, start = n->y + n->h - view.y - view.h + offset,
      moved = offset - start,
      limit = next ? next->y - next->stuck - n->y - 2 * n->h : 0;
  if (start <= 0) {
    return 0;
  }
  return limit > 0 && moved > limit ? limit : moved;
}

/* React Native's hiddenOnScroll: a header hides as far as the contents moved on, and
 * comes back as far as they move back. UP is how far its place is above the edge. */
static int hidden_by_scroll(ScrollBox *scroll, const Node *n, int up) {
  int hidden = scroll->hidden + scroll->layout_y - scroll->hidden_from;
  hidden = hidden > n->h ? n->h : hidden;
  scroll->hidden = hidden > 0 ? hidden : 0;
  scroll->hidden_from = scroll->layout_y;
  return scroll->hidden < up ? scroll->hidden : up;
}

void layout_stick(Bundle *b, int container, int top, LayoutMark end) {
  if (container < 0) {
    end = root_end;
  }
  for (int i = nsticky - 1; i >= 0; i--) {
    StickyRange range = sticky[i];
    Node *n = &b->node[range.index];
    const Style *st = &b->style[n->style_id];
    if (scrollport(b, range.index) != container || st->inset_mode[0] != STYLE_PX) {
      continue;
    }
    int dy = top + st->inset[0] - n->y;
    if (n->parent >= 0) {
      const Node *parent = &b->node[n->parent];
      int limit = parent->y + parent->h - (n->y + n->h);
      dy = dy < limit ? dy : limit;
    }
    const int up = top - n->y;
    const Node *next = n->sticky_pushed ? next_sticky(b, i) : NULL;
    if ((n->sticky_pushed & 3) == 2) {
      dy = stick_below(b, container, n, next);
    } else if (next) {
      int limit = next->y - next->stuck - (n->y + n->h);
      dy = dy < limit ? dy : limit;
    }
    dy = dy > 0 ? dy : 0;
    if (n->sticky_pushed & 4 && up > 0 && container >= 0) {
      dy -= hidden_by_scroll(b->node[container].scroll, n, up);
    }
    if (!dy) {
      continue;
    }
    n->stuck = dy;
    layout_scene_shift(b, range.from, range.to, 0, dy);
    layout_shift_nodes(b, range.index, 0, dy);
    if (range.to.paint > end.paint || range.to.button > end.button) {
      continue;
    }
    int painted[] = {range.from.paint, range.to.paint};
    int pressed[] = {range.from.button, range.to.button};
    raise_commands(b, painted, pressed, end.paint, end.button);
  }
}

void bundle_layout_forget(Bundle *b) {
  text_layout_clear_cache();
  for (int i = 0; i < b->nnode; i++) {
    bundle_layout_cache_free(b->node[i].layout_cache);
    b->node[i].layout_cache = NULL;
  }
}

void bundle_layout_all(Bundle *b) {
  int y = 0;
  nsticky = 0;

  for (int i = 0; i < b->nlines; i++) {
    free(b->linepool[i]);
  }

  app_clear_paint(&b->scene);
  b->scene.nfontstacks = b->nfontstacks;
  for (int i = 0; i < b->nfontstacks; i++) {
    b->scene.fontstack_len[i] = b->fontstack_len[i];
    memcpy(b->scene.fontstacks[i], b->fontstacks[i],
           (size_t)b->fontstack_len[i] * sizeof *b->fontstacks[i]);
  }
  platform_use_fonts(&b->scene);
  b->nlines = 0;
  ui_selection_begin(b);
  a11y_layout_changed();
  /* Reset geometry and collect sticky roots together. Most scenes need
   * no second walk, including when a previous layout had a sticky child. */
  int first_sticky = b->nnode, last_sticky = -1;
  for (int i = 0; i < b->nnode; i++) {
    Node *node = &b->node[i];
    node->sticky_within = b->style[node->style_id].position == POSITION_STICKY;
    if (node->sticky_within) {
      if (last_sticky < 0) {
        first_sticky = i;
      }
      last_sticky = i;
    }
    node->stuck = 0;
    node->clipped = 0;
    node->shape_count = 0;
    node->transformed = 0;
    node->outer_shape_count = 0;
    if (node->scroll) {
      ScrollBox *scroll = node->scroll;
      scroll->retained = scroll->slides = 0;
      scroll->clip_count = scroll->paint_clips = 0;
      scroll->shaped_count = scroll->shaped_paints = 0;
    }
  }
  for (int i = first_sticky; i <= last_sticky; i++) {
    if (b->node[i].sticky_within) {
      for (int at = b->node[i].parent; at >= 0 && !b->node[at].sticky_within;
           at = b->node[at].parent) {
        b->node[at].sticky_within = 1;
      }
    }
  }
  int outer_height = containing_height;
  containing_height = b->scene.h;
  cb_x = 0;
  cb_y = 0;
  cb_w = b->scene.w;
  cb_h = b->scene.h;
  cb_owner = -1;
  ndef = 0;
  for (int i = 0; i < b->nrootkids; i++) {
    const Node *root = &b->node[b->rootkids[i]];
    const Style *style = &b->style[root->style_id];
    if (style->html) {
      b->scene.bg = html_canvas_color(b, root);
    } else if (!i && !b->has_background) {
      b->scene.bg = layout_page_background(style);
    }
    y = layout_node(b, b->rootkids[i], 0, y, b->scene.w, layout_page_text(style), 16, 0,
                    0, 0);
  }
  root_end = layout_scene_mark(b);
  /* Positioned children of the window itself paint above everything. */
  flush_deferred(b, -1);
  containing_height = outer_height;
}
