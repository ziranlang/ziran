#include "internal.h"
#include "../scroll.h"
#include "../css/border.h"
#include "../labels.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

void layout_paint(Bundle *b, int kind, int index) {
  if (b->scene.npaint >= MAX_PAINT) {
    bundle_fatal("too many paint commands");
  }
  app_room(&b->scene, APP_ROOM_PAINT, b->scene.npaint + 1);
  b->scene.paint[b->scene.npaint++] = (AppPaint){.kind = kind, .index = index};
}

void layout_add_text(Bundle *b, int x, int y, float size, int font, int weight,
                     int italic, unsigned long color, const char *s) {
  AppText *t;

  if (b->scene.ntext >= MAX_TEXT) {
    bundle_fatal("too many text lines");
  }
  app_room(&b->scene, APP_ROOM_TEXT, b->scene.ntext + 1);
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
  app_room(&b->scene, APP_ROOM_RECT, b->scene.nrect + 1);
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
                       float size, int font, int weight, int italic, int radius,
                       int border, unsigned long border_color) {
  AppButton *btn;

  if (b->scene.nbutton >= MAX_BUTTON) {
    bundle_fatal("too many buttons");
  }
  app_room(&b->scene, APP_ROOM_BUTTON, b->scene.nbutton + 1);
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
  btn->foreground = 0xffffff;
  if (kind == 0) {
    layout_paint(b, PaintButton, b->scene.nbutton - 1);
  }
}

void layout_register_gestures(Bundle *b, Node *n) {
  if (label_target(b, (int)(n - b->node)) >= 0 && n->w > 0 && n->h > 0) {
    layout_add_button(b, n->x, n->y, n->w, n->h, 0, NULL, 0, (int)(n - b->node), 7, 0,
                      0, 0, 0, 0, 0, 0);
  }
  if (n->drag_event != 0xFFFF && n->w > 0 && n->h > 0) {
    int arg = n->drag_arg < 0 ? 0 : n->drag_arg;
    layout_add_button(b, n->x, n->y, n->w, n->h, 0, NULL, n->drag_event, arg, 1, 13, 0,
                      0, 0, 0, 0, 0);
  }
  if (n->drop_event != 0xFFFF && n->w > 0 && n->h > 0) {
    int arg = n->drop_arg < 0 ? 0 : n->drop_arg;
    layout_add_button(b, n->x, n->y, n->w, n->h, 0, NULL, n->drop_event, arg, 2, 13, 0,
                      0, 0, 0, 0, 0);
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
  for (ScrollBox *scroll = b->scroll_boxes; scroll; scroll = scroll->next) {
    if (scroll->content.to.paint > mark.paint) {
      scroll->retained = scroll->slides = 0;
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

/* A layout shift moves the clips and round corners with the contents. During retained
 * scrolling the viewport stays put: its own corners and those around it, too, and the
 * caller moves the ones inside. Set the pan clip here so a second pass need not
 * undo or replace clip translations on every paint command. */
static void shift_scene(Bundle *b, LayoutMark from, LayoutMark to, int dx, int dy,
                        int move_clips, const AppClip *port) {
  for (int i = from.paint; i < to.paint; i++) {
    if (port) {
      b->scene.paint[i].clip = *port;
    } else if (move_clips && b->scene.paint[i].clipped) {
      b->scene.paint[i].clip.x += dx;
      b->scene.paint[i].clip.y += dy;
    }
    if (move_clips && b->scene.paint[i].shape_count) {
      b->scene.paint[i].shape.x += dx;
      b->scene.paint[i].shape.y += dy;
    }
    if (app_transform_group(&b->scene.paint[i])) {
      app_transform_shift(b->scene.paint[i].transform, (float)dx, (float)dy);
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

void layout_scene_shift(Bundle *b, LayoutMark from, LayoutMark to, int dx, int dy) {
  shift_scene(b, from, to, dx, dy, 1, NULL);
}

void layout_scene_scroll(Bundle *b, LayoutContents content, int dx, int dy,
                         const AppClip *port) {
  shift_scene(b, content.from, content.to, dx, dy, 0, port);
}

void layout_shift_nodes(Bundle *b, int index, int dx, int dy) {
  Node *n = &b->node[index];
  n->x += dx;
  n->y += dy;
  if (n->clipped) {
    n->clip.x += dx;
    n->clip.y += dy;
  }
  if (n->shape_count) {
    n->shape.x += dx;
    n->shape.y += dy;
  }
  if (n->transformed) {
    app_transform_shift(n->transform, (float)dx, (float)dy);
    n->outer_shape.x += dx;
    n->outer_shape.y += dy;
  }
  for (int i = 0; i < n->nkids; i++) {
    layout_shift_nodes(b, n->kids[i], dx, dy);
  }
}

/* Save only nested clips, before intersection with the stationary viewport.
 * Keep them relative to the content origin so a row clipped out at either edge
 * can become visible again without measuring or rebuilding the layout. */
static void remember_clip(Bundle *b, ScrollBox *port, int index, AppClip clip) {
  if (port->clip_count == port->clip_capacity) {
    int capacity = port->clip_capacity ? port->clip_capacity * 2 : 16;
    ScrollClip *items = realloc(port->clips, (size_t)capacity * sizeof *items);
    if (!items) {
      bundle_fatal("cannot retain scroll clips");
    }
    port->clips = items;
    port->clip_capacity = capacity;
  }
  Node *n = &b->node[port->index];
  clip.x -= n->x - port->layout_x;
  clip.y -= n->y - port->layout_y;
  port->clips[port->clip_count++] = (ScrollClip){index, clip};
}

/* A shape that a paint or an element has before the scrollport's own pass came from the
 * contents and moves with them. The port's corners and those of its ancestors,
 * inherited later, stay with the viewport. */
static void remember_shape(ScrollBox *port, int index) {
  if (port->shaped_count == port->shaped_capacity) {
    int capacity = port->shaped_capacity ? port->shaped_capacity * 2 : 16;
    int *items = realloc(port->shaped, (size_t)capacity * sizeof *items);
    if (!items) {
      bundle_fatal("cannot retain scroll shapes");
    }
    port->shaped = items;
    port->shaped_capacity = capacity;
  }
  port->shaped[port->shaped_count++] = index;
}

/* Whether an element that leaves the flow has its containing block in the scrollport
 * or is placed by the scrollport itself. Then it moves with the contents. */
static int placed_within(const Bundle *b, int index, int port) {
  if (b->style[b->node[index].style_id].position == POSITION_FIXED) {
    return 0;
  }
  for (int at = b->node[index].parent; at >= 0; at = b->node[at].parent) {
    if (b->style[b->node[at].style_id].position != POSITION_STATIC) {
      return 1;
    }
    if (at == port) {
      break;
    }
  }
  return b->node[port].swipe_threshold != 0;
}

static void clip_node(Bundle *b, int index, AppClip clip, ScrollBox *port,
                      const AppShape *inherit) {
  Node *n = &b->node[index];
  if (port) {
    // Absolutely positioned artwork belongs to its row or page. Its paint range has
    // already been validated by layout_clip_contents. Fixed descendants are anchored
    // to the window, and others to what contains the scrollport.
    if (layout_out_of_flow(&b->style[n->style_id]) &&
        !placed_within(b, index, port->index)) {
      port->retained = SCROLL_STATIC;
      port->slides = 0;
    }
    if (n->clipped) {
      remember_clip(b, port, index, n->clip);
    }
    if (n->transformed ? n->outer_shape_count : n->shape_count) {
      remember_shape(port, index);
    }
  }
  if (n->transformed) {
    /* The clip applies in the parent's coordinates. The element's own
     * shape and its descendants' clips stay in its own. */
    if (inherit && inherit->kind && !n->outer_shape_count) {
      n->outer_shape = *inherit;
      n->outer_shape_count = 1;
    }
    n->clip = n->clipped ? app_clip_intersect(n->clip, clip) : clip;
    n->clipped = 1;
    return;
  }
  if (inherit && inherit->kind && !n->shape_count) {
    n->shape = *inherit;
    n->shape_count = 1;
  }
  n->clip = n->clipped ? app_clip_intersect(n->clip, clip) : clip;
  n->clipped = 1;
  for (int i = 0; i < n->nkids; i++) {
    clip_node(b, n->kids[i], clip, port, n->shape_count ? &n->shape : inherit);
  }
}

void layout_clear_clips(Bundle *b, int index) {
  Node *n = &b->node[index];
  n->clipped = 0;
  n->shape_count = 0;
  n->outer_shape_count = 0;
  for (int i = 0; i < n->nkids; i++) {
    layout_clear_clips(b, n->kids[i]);
  }
}

AppClip layout_content_clip(const Bundle *b, int index) {
  const Node *n = &b->node[index];
  const Style *s = &b->style[n->style_id];
  int border = (s->flags & STYLE_BORDER) ? s->border : 0;
  AppClip clip = {n->x + border, n->y + border, n->w - 2 * border, n->h - 2 * border};
  if (s->html) {
    int left = css_border_width(s, 3), top = css_border_width(s, 0);
    clip = (AppClip){n->x + left, n->y + top, n->w - left - css_border_width(s, 1),
                     n->h - top - css_border_width(s, 2)};
  }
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
  return clip;
}

void layout_clip_contents(Bundle *b, int index, int first_paint) {
  Node *n = &b->node[index];
  AppClip clip = layout_content_clip(b, index);
  const Style *style = &b->style[n->style_id];
  ScrollBox *port = n->scroll;
  int radius = 0;
  if (port) {
    port->shaped_count = port->shaped_paints = 0;
  }
  if (style->border_css.radius_set || style->radius) {
    CssBorderPaint border;
    css_border_prepare(style, n->w, n->h, style->color, &border);
    /* A uniform inner curve can be carried by the image mask when the
     * replaced content exactly fills the parent's overflow clip. */
    radius = (int)(border.radius[0] - border.width[0]);
    for (int i = 0; i < 8; i++) {
      if (border.radius[i] != border.radius[0] ||
          border.width[i / 2] != border.width[0]) {
        radius = 0;
      }
    }
    if (radius > 0) {
      if (2 * radius > clip.w) {
        radius = clip.w / 2;
      }
      if (2 * radius > clip.h) {
        radius = clip.h / 2;
      }
    }
  }
  /* Corner rounding rides the clip only while the element stays put, so a
   * retained pan keeps its plain clips and this subtree repaints in full. */
  int rounded = radius > 0 && clip.w > 0 && clip.h > 0 && clip.x > INT_MIN / 8 &&
                clip.y > INT_MIN / 8;
  if (port && (port->retained == SCROLL_PAN || port->slides)) {
    if (rounded && port->retained == SCROLL_PAN) {
      port->retained = SCROLL_STATIC;
    }
    if (first_paint > port->content.from.paint ||
        port->content.to.paint != b->scene.npaint) {
      port->retained = port->retained == SCROLL_PAN ? SCROLL_STATIC : port->retained;
      port->slides = 0;
      port = NULL;
    } else {
      port->clip_count = 0;
    }
  } else {
    port = NULL;
  }
  for (int i = first_paint; i < b->scene.npaint; i++) {
    AppPaint *p = &b->scene.paint[i];
    if (port && i >= port->content.from.paint && p->clipped) {
      remember_clip(b, port, i, p->clip);
    }
    if (port && i >= port->content.from.paint && p->shape_count) {
      remember_shape(port, i);
    }
    if (style->html && radius > 0 && p->kind == PaintImage) {
      AppImage *image = &b->scene.image[p->index];
      if (image->x == clip.x && image->y == clip.y && image->w == clip.w &&
          image->h == clip.h && image->radius < radius) {
        image->radius = radius;
      }
    }
    p->clip = p->clipped ? app_clip_intersect(p->clip, clip) : clip;
    p->clipped = 1;
    if (rounded && !p->shape_count) {
      p->shape = (AppShape){.kind = APP_SHAPE_ROUND,
                            .x = clip.x,
                            .y = clip.y,
                            .w = clip.w,
                            .h = clip.h,
                            .radius = radius};
      p->shape_count = 1;
    }
    /* A transform group takes the clip as a whole; its commands keep the
     * clips of their own coordinates. */
    if (app_transform_group(p)) {
      i = layout_group_end(b, i);
    }
  }
  if (port) {
    port->paint_clips = port->clip_count;
    port->shaped_paints = port->shaped_count;
    port->shape = (AppShape){0};
  }
  AppShape inherit = {0};
  if (rounded) {
    inherit = (AppShape){.kind = APP_SHAPE_ROUND,
                         .x = clip.x,
                         .y = clip.y,
                         .w = clip.w,
                         .h = clip.h,
                         .radius = radius};
    if (port) {
      port->shape = inherit;
    }
    if (!n->shape_count) {
      n->shape = inherit;
      n->shape_count = 1;
    }
  }
  for (int i = 0; i < n->nkids; i++) {
    clip_node(b, n->kids[i], clip, port, rounded ? &inherit : NULL);
  }
}
