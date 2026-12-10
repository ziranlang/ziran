#include "internal.h"
#include "../scroll.h"
#include "../labels.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

void layout_paint(Bundle *b, int kind, int index) {
  if (b->scene.npaint >= MAX_PAINT) {
    bundle_fatal("too many paint commands");
  }
  b->scene.paint[b->scene.npaint++] = (AppPaint){.kind = kind, .index = index};
}

void layout_add_text(Bundle *b, int x, int y, int size, int font, int weight,
                     int italic, unsigned long color, const char *s) {
  AppText *t;

  if (b->scene.ntext >= MAX_TEXT) {
    bundle_fatal("too many text lines");
  }
  t = &b->scene.text[b->scene.ntext++];
  memset(t, 0, sizeof *t);
  t->x = x;
  t->y = y;
  t->size = size;
  t->font = font;
  t->weight = (unsigned char)weight;
  t->italic = (unsigned char)italic;
  t->color = color;
  t->text = (char *)s;
  layout_paint(b, PaintText, b->scene.ntext - 1);
}

int layout_add_rect(Bundle *b, int x, int y, int w, int h, unsigned long color,
                    int radius, int border, unsigned long border_color) {
  AppRect *r;

  if (b->scene.nrect >= MAX_RECT) {
    bundle_fatal("too many rectangles");
  }
  r = &b->scene.rect[b->scene.nrect++];
  memset(r, 0, sizeof *r);
  r->x = x;
  r->y = y;
  r->w = w;
  r->h = h;
  r->color = color;
  r->radius = (unsigned char)radius;
  r->border = (unsigned char)border;
  r->border_color = border_color;
  layout_paint(b, PaintRect, b->scene.nrect - 1);
  return b->scene.nrect - 1;
}

void layout_add_button(Bundle *b, int x, int y, int w, int h, unsigned long color,
                       const char *label, int event, int arg, unsigned char kind,
                       int iter, int size, int font, int weight, int italic, int radius,
                       int border, unsigned long border_color) {
  AppButton *btn;

  if (b->scene.nbutton >= MAX_BUTTON) {
    bundle_fatal("too many buttons");
  }
  btn = &b->scene.button[b->scene.nbutton++];
  memset(btn, 0, sizeof *btn);
  btn->owner = b;
  btn->x = x;
  btn->y = y;
  btn->w = w;
  btn->h = h;
  btn->size = size;
  btn->font = font;
  btn->weight = (unsigned char)weight;
  btn->italic = (unsigned char)italic;
  btn->color = color;
  btn->label = (char *)label;
  btn->event = event;
  btn->arg = arg;
  btn->radius = (unsigned char)radius;
  btn->border = (unsigned char)border;
  btn->border_color = border_color;
  btn->kind = kind;
  btn->iter = iter;
  btn->foreground = 0xffffff;
  if (kind == 0) {
    layout_paint(b, PaintButton, b->scene.nbutton - 1);
  }
}

void layout_register_gestures(Bundle *b, Node *n) {
  if (label_target(b, (int)(n - b->node)) >= 0 && n->w > 0 && n->h > 0) {
    layout_add_button(b, n->x, n->y, n->w, n->h, 0, NULL, 0, (int)(n - b->node), 7, 0,
                      0, 0, 0, 0, 0, 0, 0);
  }
  if (n->drag_event != 0xFFFF && n->w > 0 && n->h > 0) {
    int arg = n->drag_arg < 0 ? (b->iter < 0 ? 0 : b->iter) : n->drag_arg;
    layout_add_button(b, n->x, n->y, n->w, n->h, 0, NULL, n->drag_event, arg, 1, 0, 13,
                      0, 0, 0, 0, 0, 0);
  }
  if (n->drop_event != 0xFFFF && n->w > 0 && n->h > 0) {
    int arg = n->drop_arg < 0 ? (b->iter < 0 ? 0 : b->iter) : n->drop_arg;
    layout_add_button(b, n->x, n->y, n->w, n->h, 0, NULL, n->drop_event, arg, 2, 0, 13,
                      0, 0, 0, 0, 0, 0);
  }
}

LayoutMark layout_scene_mark(const Bundle *b) {
  LayoutMark m;
  m.text = b->scene.ntext;
  m.rect = b->scene.nrect;
  m.button = b->scene.nbutton;
  m.image = b->scene.nimage;
  m.paint = b->scene.npaint;
  m.lines = b->nlines;
  return m;
}

void layout_scene_restore(Bundle *b, LayoutMark mark) {
  for (int i = 0; i < b->nnode; i++) {
    ScrollBox *scroll = b->node[i].scroll;
    if (scroll && scroll->retained && scroll->content.to.paint > mark.paint) {
      scroll->retained = 0;
    }
  }
  while (b->nlines > mark.lines) {
    free(b->linepool[--b->nlines]);
  }
  b->scene.ntext = mark.text;
  b->scene.nrect = mark.rect;
  b->scene.nbutton = mark.button;
  b->scene.nimage = mark.image;
  b->scene.npaint = mark.paint;
}

void layout_scene_shift(Bundle *b, LayoutMark from, LayoutMark to, int dx, int dy) {
  for (int i = from.paint; i < to.paint; i++) {
    if (b->scene.paint[i].clipped) {
      b->scene.paint[i].clip.x += dx;
      b->scene.paint[i].clip.y += dy;
    }
  }
  for (int i = from.text; i < to.text; i++) {
    b->scene.text[i].x += dx;
    b->scene.text[i].y += dy;
    if (b->scene.text[i].clip_w) {
      b->scene.text[i].clip_x += dx;
      b->scene.text[i].clip_y += dy;
    }
  }
  for (int i = from.rect; i < to.rect; i++) {
    b->scene.rect[i].x += dx;
    b->scene.rect[i].y += dy;
  }
  for (int i = from.button; i < to.button; i++) {
    b->scene.button[i].x += dx;
    b->scene.button[i].y += dy;
  }
  for (int i = from.image; i < to.image; i++) {
    b->scene.image[i].x += dx;
    b->scene.image[i].y += dy;
  }
}

void layout_shift_nodes(Bundle *b, int index, int dx, int dy) {
  Node *n = &b->node[index];
  n->x += dx;
  n->y += dy;
  if (n->clipped) {
    n->clip.x += dx;
    n->clip.y += dy;
  }
  for (int i = 0; i < n->nkids; i++) {
    layout_shift_nodes(b, n->kids[i], dx, dy);
  }
}

static void clip_node(Bundle *b, int index, AppClip clip) {
  Node *n = &b->node[index];
  n->clip = n->clipped ? app_clip_intersect(n->clip, clip) : clip;
  n->clipped = 1;
  for (int i = 0; i < n->nkids; i++) {
    clip_node(b, n->kids[i], clip);
  }
}

void layout_clear_clips(Bundle *b, int index) {
  Node *n = &b->node[index];
  n->clipped = 0;
  for (int i = 0; i < n->nkids; i++) {
    layout_clear_clips(b, n->kids[i]);
  }
}

void layout_clip_contents(Bundle *b, int index, int first_paint) {
  Node *n = &b->node[index];
  Style *s = &b->style[n->style_id];
  int border = (s->flags & STYLE_BORDER) ? s->border : 0;
  AppClip clip = {n->x + border, n->y + border, n->w - 2 * border, n->h - 2 * border};
  if (clip.w < 0) {
    clip.w = 0;
  }
  if (clip.h < 0) {
    clip.h = 0;
  }
  if (s->overflow_x == OVERFLOW_VISIBLE) {
    clip.x = INT_MIN / 4;
    clip.w = INT_MAX / 2;
  }
  if (s->overflow_y == OVERFLOW_VISIBLE) {
    clip.y = INT_MIN / 4;
    clip.h = INT_MAX / 2;
  }
  for (int i = first_paint; i < b->scene.npaint; i++) {
    AppPaint *p = &b->scene.paint[i];
    p->clip = p->clipped ? app_clip_intersect(p->clip, clip) : clip;
    p->clipped = 1;
  }
  for (int i = 0; i < n->nkids; i++) {
    clip_node(b, n->kids[i], clip);
  }
}
