#include "internal.h"
#include "../scroll.h"
#include <limits.h>

static int counts_up(const Bundle *b, const ScrollBox *s) {
  return b->node[s->index].yoga && s->begin_x;
}

int ui_scroll_left(const Bundle *b, const ScrollBox *s) {
  return counts_up(b, s) ? s->begin_x - s->x : s->x - s->begin_x;
}

double ui_scroll_place(const Bundle *b, const ScrollBox *s, double x) {
  return s->begin_x + (counts_up(b, s) ? -x : x);
}

static int clamp(int value, int maximum) {
  return value < 0 ? 0 : value > maximum ? maximum : value;
}

/* How far contents reach. */
typedef struct {
  int left, right, bottom;
  int top, base, offset, ready_from, ready_to;
} Reach;

static void extent(AppClip box, Reach *reach) {
  if (box.w <= 0 || box.h <= 0) {
    return;
  }
  if (box.x < reach->left) {
    reach->left = box.x;
  }
  if (box.x + box.w > reach->right) {
    reach->right = box.x + box.w;
  }
  if (box.y + box.h > reach->bottom) {
    reach->bottom = box.y + box.h;
  }
}

/* MATRIX maps the coordinates of a transformed ancestor's subtree into the
 * scrollport's, or is NULL outside one. */
static void child_extent(const Bundle *b, int index, const float *matrix, Reach *reach,
                         int nested) {
  const Node *n = &b->node[index];
  const float *outer = matrix;
  float mapped[6];
  if (n->transformed) {
    if (outer) {
      app_transform_multiply(outer, n->transform, mapped);
    } else {
      memcpy(mapped, n->transform, sizeof mapped);
    }
    matrix = mapped;
  }
  AppClip box = {n->x, n->y, n->w, n->h};
  if (matrix) {
    box = app_transform_extent(matrix, box, 0);
  }
  if (n->clipped) {
    /* A transformed element's clip is in its parent's coordinates. */
    const float *space = n->transformed ? outer : matrix;
    box =
        app_clip_intersect(box, space ? app_transform_bounds(space, n->clip) : n->clip);
  }
  extent(box, reach);
  /* Gaps still contribute to the full scroll extent. Only the interval between
   * the nearest ones may move without first asking for another row window. */
  if (!nested && n->virtual_gap && box.h > 0) {
    int above = box.y + box.h - reach->top, below = box.y - reach->base;
    if (above <= reach->offset) {
      if (above > reach->ready_from) {
        reach->ready_from = above;
      }
    } else if (below >= reach->offset) {
      if (below < reach->ready_to) {
        reach->ready_to = below;
      }
    } else {
      reach->ready_from = reach->ready_to = reach->offset;
    }
  }
  for (int i = 0; i < n->nkids; i++) {
    child_extent(b, n->kids[i], matrix, reach, nested || n->scroll);
  }
}

void layout_scroll_contents(Bundle *b, int index, LayoutContents content) {
  Node *n = &b->node[index];
  ScrollBox *scroll = n->scroll;
  if (!scroll) {
    return;
  }
  const Style *s = &b->style[n->style_id];
  int border = (s->flags & STYLE_BORDER) ? s->border : 0;
  Reach reach = {.left = n->x + n->w - border,
                 .right = n->x + border,
                 .bottom = n->y + border,
                 .top = n->y + border,
                 .base = n->y + n->h - border,
                 .offset = scroll->y,
                 .ready_to = INT_MAX};
  for (int i = 0; i < n->nkids; i++) {
    child_extent(b, n->kids[i], NULL, &reach, 0);
  }
  /* The scrollport can move these commands in place if their clip comes
   * entirely from its own viewport and the fixed ancestor clips. */
  int retained =
      content.from.paint < content.to.paint && s->overflow_y != OVERFLOW_VISIBLE;
  int grouped = 0;
  for (int i = content.from.paint; i < content.to.paint; i++) {
    AppPaint *p = &b->scene.paint[i];
    if (app_transform_group(p)) {
      /* Transformed boxes already extend the content through their nodes,
       * and their commands cannot move with plain clips. */
      grouped = 1;
      i = layout_group_end(b, i);
      continue;
    }
    if (p->clipped) {
      retained = 0;
    }
    if (p->kind != PaintText) {
      continue;
    }
    /* A nested viewport already bounds its text. If the entire clip is
     * inside the measured reach, no glyph can extend a scroll limit. */
    if (p->clipped &&
        (p->clip.w <= 0 || p->clip.h <= 0 ||
         (p->clip.x >= reach.left && p->clip.x + p->clip.w <= reach.right &&
          p->clip.y + p->clip.h <= reach.bottom))) {
      continue;
    }
    AppText *t = &b->scene.text[p->index];
    TextFont font = {t->font, t->size, t->weight, t->italic, t->letter_spacing};
    AppClip box = {t->x, t->y, text_font_width(font, t->text),
                   platform_text_height(t->font, t->size, t->weight, t->italic)};
    if (p->clipped) {
      box = app_clip_intersect(box, p->clip);
    }
    extent(box, &reach);
  }
  int dm, dp;
  float ds;
  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  const int own = !!(s->flags & STYLE_PADDING), pl = own ? s->padding[3] : dp,
            pr = own ? s->padding[1] : dp, pb = own ? s->padding[2] : dp;
  const int over = s->text_direction ? n->x + border + pl - reach.left
                                     : reach.right + pr - (n->x + n->w - border);
  const int max_x = s->overflow_x >= OVERFLOW_HIDDEN ? clamp(over, INT_MAX) : 0;
  /* From right to left the contents begin at the right end and grow to the left. */
  const int begin = s->text_direction ? max_x : 0;
  scroll->x += begin - scroll->begin_x;
  scroll->begin_x = begin;
  scroll->max_x = max_x;
  scroll->max_y = s->overflow_y >= OVERFLOW_HIDDEN
                      ? clamp(reach.bottom + pb - (n->y + n->h - border), INT_MAX)
                      : 0;
  scroll->ready_from = clamp(reach.ready_from, scroll->max_y);
  scroll->ready_to = clamp(reach.ready_to, scroll->max_y);
  if (scroll->max_y > 0 && s->overflow_y >= OVERFLOW_AUTO &&
      s->overflow_x != OVERFLOW_VISIBLE && content.from.paint < content.to.paint) {
    retained = SCROLL_PAN;
  }
  // A paged viewport has its current child at the origin and a clipped
  // neighbour on either side. Its signed offset belongs only to a gesture.
  if (n->swipe_threshold > 0 && content.from.paint < content.to.paint) {
    retained = SCROLL_PAN;
    scroll->x = 0;
  }
  if (n->page_artwork) {
    for (int i = content.from.image; i < content.to.image; i++) {
      b->scene.image[i].paged = 1;
    }
  }
  /* A retained blit moves in window pixels. A transformed ancestor can
   * change both the direction and the distance of that movement. */
  for (int at = index; retained && at >= 0; at = b->node[at].parent) {
    if (b->style[b->node[at].style_id].transform_set) {
      retained = 0;
    }
  }
  if (grouped || n->select_rows) {
    retained = 0;
  }
  if (layout_sticky(b, index)) {
    retained = 0;
  }
  scroll->retained = retained;
  scroll->slides = content.from.paint < content.to.paint && !n->select_rows &&
                   !layout_sticky(b, index);
  if (retained || scroll->slides) {
    scroll->content = content;
  }
  scroll->layout_x = clamp(scroll->x, scroll->max_x);
  scroll->layout_y = clamp(scroll->y, scroll->max_y);
  int dx = begin - scroll->layout_x, dy = -scroll->layout_y;
  if (dx || dy) {
    layout_scene_shift(b, content.from, content.to, dx, dy);
    for (int i = 0; i < n->nkids; i++) {
      layout_shift_nodes(b, n->kids[i], dx, dy);
    }
  }
  layout_stick(b, index, layout_content_clip(b, index).y, content.to);
}

/* A nested clip must be intersected with the viewport again after a move.
 * A scroll ancestor can also gain or lose extent as outer axes become visible. */
static int nested_clip(const Bundle *b, const Node *n) {
  for (int i = 0; i < n->nkids; i++) {
    const Node *child = &b->node[n->kids[i]];
    const Style *style = &b->style[child->style_id];
    if (style->overflow_x != OVERFLOW_VISIBLE ||
        style->overflow_y != OVERFLOW_VISIBLE || nested_clip(b, child)) {
      return 1;
    }
  }
  return 0;
}

/* Within a transformed element every shape is in its own coordinates and moves.
 * Elsewhere only the shapes that came from the contents do; see reposition_shapes(). */
static void reposition_nodes(Bundle *b, Node *n, int dx, int dy, const AppClip *clip,
                             int own) {
  for (int i = 0; i < n->nkids; i++) {
    Node *child = &b->node[n->kids[i]];
    child->x += dx;
    child->y += dy;
    if (child->transformed) {
      app_transform_shift(child->transform, (float)dx, (float)dy);
    }
    if (own) {
      child->outer_shape.x += dx;
      child->outer_shape.y += dy;
    }
    if (own || child->transformed) {
      child->shape.x += dx;
      child->shape.y += dy;
    }
    if (clip) {
      child->clip = *clip;
    }
    reposition_nodes(b, child, dx, dy, clip, own || child->transformed);
  }
}

/* Paints and hit tests keep the same corners. */
static void reposition_shapes(Bundle *b, const ScrollBox *port, int dx, int dy) {
  for (int i = 0; i < port->shaped_count; i++) {
    int index = port->shaped[i];
    AppShape *shape;
    if (i < port->shaped_paints) {
      shape = &b->scene.paint[index].shape;
    } else {
      Node *n = &b->node[index];
      shape = n->transformed ? &n->outer_shape : &n->shape;
    }
    shape->x += dx;
    shape->y += dy;
  }
}

/* A captured gesture already moved its measured bounds and confirmed that
 * the current children cover the viewport. Shift geometry and restore the
 * inner clips against the port and its fixed ancestors, including hit boxes. */
ScrollBox *ui_scroll_pan(Bundle *b, UiScroll *state) {
  ScrollBox *move = NULL;
  for (ScrollBox *s = state->first; s; s = s->next) {
    if (s->x != s->layout_x || s->y != s->layout_y) {
      if (move || s->retained != SCROLL_PAN) {
        return 0;
      }
      move = s;
    }
  }
  if (!move) {
    return 0;
  }
  Node *n = &b->node[move->index];
  AppClip port = layout_content_clip(b, move->index);
  if (n->clipped) {
    port = app_clip_intersect(port, n->clip);
  }
  int dx = move->layout_x - move->x, dy = move->layout_y - move->y;
  layout_scene_scroll(b, move->content, dx, dy, &port);
  reposition_nodes(b, n, dx, dy, &port, 0);
  reposition_shapes(b, move, dx, dy);
  for (int i = 0; i < move->clip_count; i++) {
    ScrollClip item = move->clips[i];
    item.clip.x += n->x - move->x;
    item.clip.y += n->y - move->y;
    AppClip clip = app_clip_intersect(item.clip, port);
    if (i < move->paint_clips) {
      b->scene.paint[item.index].clip = clip;
    } else {
      b->node[item.index].clip = clip;
    }
  }
  move->layout_x = move->x;
  move->layout_y = move->y;
  move->viewport = port;
  return move;
}

int ui_scroll_reposition(Bundle *b, UiScroll *state, AppScrollPaint *paint) {
  ScrollBox *move = NULL;
  for (ScrollBox *scroll = state->first; scroll; scroll = scroll->next) {
    if (scroll->x != scroll->layout_x || scroll->y != scroll->layout_y) {
      if (move || !scroll->retained ||
          (scroll->retained == SCROLL_PAN && scroll->clip_count)) {
        return 0;
      }
      move = scroll;
    }
  }
  if (!move) {
    return 0;
  }
  Node *n = &b->node[move->index];
  for (int i = n->parent; i >= 0; i = b->node[i].parent) {
    if (b->node[i].scroll) {
      return 0;
    }
  }
  if (nested_clip(b, n)) {
    return 0;
  }
  LayoutContents content = move->content;
  int dx = move->layout_x - move->x, dy = move->layout_y - move->y;
  layout_scene_scroll(b, content, dx, dy, NULL);
  reposition_nodes(b, n, dx, dy, NULL, 0);
  reposition_shapes(b, move, dx, dy);
  if (!dx) {
    *paint = (AppScrollPaint){content.from.paint, content.to.paint, dy};
  }
  move->layout_x = move->x;
  move->layout_y = move->y;
  return 1;
}

/* Reveal from the innermost scrollport outwards. Track the resulting target
 * rectangle so one subsequent layout can apply every ancestor's new offset. */
int layout_scroll_reveal(Bundle *b, int index) {
  if (index < 0) {
    return 0;
  }
  Node *target = &b->node[index];
  return layout_scroll_reveal_box(
      b, index, (AppClip){target->x, target->y, target->w, target->h});
}

int layout_scroll_reveal_box(Bundle *b, int index, AppClip box) {
  Node *target = &b->node[index];
  if (target->dialog_open || target->popover_open) {
    return 0;
  }
  int changed = 0;
  for (int i = target->parent; i >= 0; i = b->node[i].parent) {
    Node *n = &b->node[i];
    ScrollBox *s = n->scroll;
    if (!s || n->focus_rests || n->w <= 0 || n->h <= 0) {
      if (n->dialog_open || n->popover_open) {
        break;
      }
      continue;
    }
    const Style *st = &b->style[n->style_id];
    int border = (st->flags & STYLE_BORDER) ? st->border : 0;
    AppClip port = {n->x + border, n->y + border, n->w - 2 * border, n->h - 2 * border};
    int dx = box.x < port.x                    ? box.x - port.x
             : box.x + box.w > port.x + port.w ? box.x + box.w - port.x - port.w
                                               : 0;
    int dy = box.y < port.y                    ? box.y - port.y
             : box.y + box.h > port.y + port.h ? box.y + box.h - port.y - port.h
                                               : 0;
    int x = clamp(s->x, s->max_x), y = clamp(s->y, s->max_y);
    int next_x = clamp(x + dx, s->max_x), next_y = clamp(y + dy, s->max_y);
    dx = next_x - x;
    dy = next_y - y;
    s->x = next_x;
    s->y = next_y;
    box.x -= dx;
    box.y -= dy;
    changed |= dx != 0 || dy != 0;
    if (n->dialog_open || n->popover_open) {
      break;
    }
  }
  return changed;
}
