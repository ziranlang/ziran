#include "internal.h"
#include "../scroll.h"
#include <limits.h>

static int clamp(int value, int maximum) {
  return value < 0 ? 0 : value > maximum ? maximum : value;
}

static void extent(AppClip box, int *right, int *bottom) {
  if (box.w <= 0 || box.h <= 0) {
    return;
  }
  if (box.x + box.w > *right) {
    *right = box.x + box.w;
  }
  if (box.y + box.h > *bottom) {
    *bottom = box.y + box.h;
  }
}

static void child_extent(const Bundle *b, int index, int *right, int *bottom) {
  const Node *n = &b->node[index];
  AppClip box = {n->x, n->y, n->w, n->h};
  if (n->clipped) {
    box = app_clip_intersect(box, n->clip);
  }
  extent(box, right, bottom);
  for (int i = 0; i < n->nkids; i++) {
    child_extent(b, n->kids[i], right, bottom);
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
  int right = n->x + border, bottom = n->y + border;
  for (int i = 0; i < n->nkids; i++) {
    child_extent(b, n->kids[i], &right, &bottom);
  }
  for (int i = content.from.paint; i < content.to.paint; i++) {
    AppPaint *p = &b->scene.paint[i];
    AppClip box = {0};
    if (p->kind == PaintText) {
      AppText *t = &b->scene.text[p->index];
      box = (AppClip){t->x, t->y,
                      text_font_width((TextFont){t->font, t->size, t->weight, t->italic,
                                                 t->letter_spacing},
                                      t->text),
                      platform_text_height(t->font, t->size, t->weight, t->italic)};
    }
    if (p->clipped) {
      box = app_clip_intersect(box, p->clip);
    }
    extent(box, &right, &bottom);
  }
  int dm, dp, ds;
  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  int pr = (s->flags & STYLE_PADDING) ? s->padding[1] : dp,
      pb = (s->flags & STYLE_PADDING) ? s->padding[2] : dp;
  scroll->max_x = s->overflow_x >= OVERFLOW_HIDDEN
                      ? clamp(right + pr - (n->x + n->w - border), INT_MAX)
                      : 0;
  scroll->max_y = s->overflow_y >= OVERFLOW_HIDDEN
                      ? clamp(bottom + pb - (n->y + n->h - border), INT_MAX)
                      : 0;
  int dx = -clamp(scroll->x, scroll->max_x), dy = -clamp(scroll->y, scroll->max_y);
  if (dx || dy) {
    layout_scene_shift(b, content.from, content.to, dx, dy);
    for (int i = 0; i < n->nkids; i++) {
      layout_shift_nodes(b, n->kids[i], dx, dy);
    }
  }
}

/* Reveal from the innermost scrollport outwards. Track the resulting target
 * rectangle so one subsequent layout can apply every ancestor's new offset. */
int layout_scroll_reveal(Bundle *b, int index) {
  if (index < 0) {
    return 0;
  }
  Node *target = &b->node[index];
  if (target->dialog_open || target->popover_open) {
    return 0;
  }
  AppClip box = {target->x, target->y, target->w, target->h};
  int changed = 0;
  for (int i = target->parent; i >= 0; i = b->node[i].parent) {
    Node *n = &b->node[i];
    ScrollBox *s = n->scroll;
    if (!s || n->w <= 0 || n->h <= 0) {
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
