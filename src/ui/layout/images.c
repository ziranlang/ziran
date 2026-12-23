#include "internal.h"
#include "images.h"
#include "../css/border.h"
#include <math.h>
#include <string.h>

static int (*measure_image)(const AppImage *, int *, int *);

void layout_image_measure_host(int (*measure)(const AppImage *, int *, int *)) {
  measure_image = measure;
}

int layout_image_measure(AppImage *image) {
  if (image->natural_checked || !measure_image) {
    return 0;
  }
  AppImage source = *image;
  if (!app_load_picture(&source)) {
    return 0;
  }
  if (measure_image(&source, &image->natural_w, &image->natural_h) < 0) {
    return 0;
  }
  image->natural_checked = 1;
  return 1;
}

static int image_extent(double value) {
  return value > 32767 ? 32767 : value > 0 ? (int)(value + 0.5) : 0;
}

void layout_image_size(Bundle *b, int index, int width, int height, int available,
                       int edges_x, int edges_y, int *image_width, int *image_height) {
  Node *node = &b->node[index];
  Style *style = &b->style[node->style_id];
  AppImage *image = &node->image;
  layout_image_measure(image);
  int natural_w = image->sw ? image->sw : image->natural_w;
  int natural_h = image->sh ? image->sh : image->natural_h;
  if (style->contain_size) {
    natural_w = natural_h = 0;
  }
  double ratio = style->aspect_ratio > 0          ? style->aspect_ratio
                 : natural_w > 0 && natural_h > 0 ? (double)natural_w / natural_h
                                                  : 0;
  int authored_w = (style->flags & STYLE_WIDTH) && style->width_mode != STYLE_AUTO;
  int authored_h = (style->flags & STYLE_HEIGHT) && style->height_mode != STYLE_AUTO &&
                   (style->height_mode != STYLE_PERCENT || height > 0);
  image->sized = authored_w && authored_h;
  int w = authored_w                ? width
          : authored_h && ratio > 0 ? image_extent(height * ratio)
                                    : natural_w;
  w = layout_limit_width(style, w, available, edges_x);
  /* A picture without a known size takes no room, as in browsers. */
  int h = authored_h ? height : ratio > 0 ? image_extent(w / ratio) : natural_h;
  int limited_h = layout_limit_height(style, h, edges_y);
  if (!authored_w && !authored_h && ratio > 0 && limited_h != h) {
    w = layout_limit_width(style, image_extent(limited_h * ratio), available, edges_x);
  }
  *image_width = w;
  *image_height = limited_h;
}

static int remap_child_font(Bundle *parent, Bundle *child, int font) {
  App *dst = &parent->scene;
  int i, j;

  if (font <= 0 || font >= child->nfontstacks) {
    return 0;
  }
  for (i = 1; i < dst->nfontstacks; i++) {
    if (dst->fontstack_len[i] != child->fontstack_len[font]) {
      continue;
    }
    for (j = 0; j < child->fontstack_len[font]; j++) {
      if (strcmp(dst->fontstacks[i][j], child->fontstacks[font][j])) {
        break;
      }
    }
    if (j == child->fontstack_len[font]) {
      return i;
    }
  }
  if (dst->nfontstacks >= 64) {
    return 0;
  }
  i = dst->nfontstacks++;
  dst->fontstack_len[i] = child->fontstack_len[font];
  for (j = 0; j < child->fontstack_len[font]; j++) {
    memcpy(dst->fontstacks[i][j], child->fontstacks[font][j], 64);
  }
  return i;
}

void layout_compose_scene(Bundle *parent, Bundle *child, int ox, int oy) {
  App *dst = &parent->scene;
  const App *src = &child->scene;
  int bases[] = {dst->nrect, dst->ntext, dst->nbutton, dst->nimage};
  for (int i = 0; i < src->nrect; i++) {
    AppRect *r;
    if (dst->nrect >= MAX_RECT) {
      bundle_fatal("too many rects");
    }
    app_room(dst, APP_ROOM_RECT, dst->nrect + 1);
    r = &dst->rect[dst->nrect++];
    *r = src->rect[i];
    r->x += ox;
    r->y += oy;
  }
  for (int i = 0; i < src->npaint; i++) {
    AppPaint command = src->paint[i];
    if (command.kind < PaintBackdrop) {
      command.index += bases[command.kind];
    } else if (command.kind == PaintBackdrop) {
      /* The embedded window's backdrop covers its own viewport. A box
       * follows the enclosing transforms and clips on both renderers. */
      if (dst->nrect >= MAX_RECT) {
        bundle_fatal("too many rects");
      }
      app_room(dst, APP_ROOM_RECT, dst->nrect + 1);
      unsigned rgba = command.index;
      command.kind = PaintRect;
      command.index = dst->nrect++;
      dst->rect[command.index] =
          (AppRect){.x = ox,
                    .y = oy,
                    .w = src->w,
                    .h = src->h,
                    .color = style_background_color(rgba >> 8, rgba & 255)};
    }
    if (command.clipped) {
      command.clip.x += ox;
      command.clip.y += oy;
    }
    if (command.shape_count) {
      command.shape.x += ox;
      command.shape.y += oy;
    }
    if (app_transform_group(&command)) {
      app_transform_shift(command.transform, (float)ox, (float)oy);
    }
    if (dst->npaint >= MAX_PAINT) {
      bundle_fatal("too many paint commands");
    }
    app_room(dst, APP_ROOM_PAINT, dst->npaint + 1);
    dst->paint[dst->npaint++] = command;
  }

  for (int i = 0; i < src->nimage; i++) {
    if (dst->nimage >= MAX_IMAGE) {
      bundle_fatal("too many images");
    }
    app_room(dst, APP_ROOM_IMAGE, dst->nimage + 1);
    AppImage *image = &dst->image[dst->nimage++];
    *image = src->image[i];
    image->owner_node = 0;
    image->x += ox;
    image->y += oy;
  }

  for (int i = 0; i < src->ntext; i++) {
    AppText *t;
    if (dst->ntext >= MAX_TEXT) {
      bundle_fatal("too many text entries");
    }
    app_room(dst, APP_ROOM_TEXT, dst->ntext + 1);
    t = &dst->text[dst->ntext++];
    *t = src->text[i];
    t->font = remap_child_font(parent, child, t->font);
    t->x += ox;
    t->y += oy;
    if (t->clip_w) {
      t->clip_x += ox;
      t->clip_y += oy;
    }
  }
  for (int i = 0; i < src->nbutton; i++) {
    AppButton *btn;
    if (dst->nbutton >= MAX_BUTTON) {
      bundle_fatal("too many buttons");
    }
    app_room(dst, APP_ROOM_BUTTON, dst->nbutton + 1);
    btn = &dst->button[dst->nbutton++];
    *btn = src->button[i];
    btn->font = remap_child_font(parent, child, btn->font);
    btn->x += ox;
    btn->y += oy;
    if (!btn->owner) {
      btn->owner = child;
    }
  }
}

int layout_image(Bundle *b, int idx, const LayoutBox *box) {
  Node *n = &b->node[idx];
  Style *st = &b->style[n->style_id];
  int bx = box->x, by = box->y, bw = box->width, avail = box->available;
  int fixed_h = box->height, mb = box->margin_bottom;
  int radius = box->radius, border = box->border;
  unsigned long border_color = box->border_color;
  if (n->child) {
    Bundle *child = n->child;
    int iw = (st->flags & STYLE_WIDTH) ? bw : child->scene.w;
    int ih = fixed_h ? fixed_h : child->scene.h;

    bundle_layout_all(child);
    layout_compose_scene(b, child, bx, by);
    n->x = bx;
    n->y = by;
    n->w = iw;
    n->h = ih;
    layout_register_gestures(b, n);
    return by + ih + mb;
  }

  int iw, ih, dm, dp;
  float ds;
  layout_elem_defaults(n->tag, &dm, &dp, &ds);
  int edges_x = layout_box_edges_x(st, dp, 0);
  int edges_y = layout_box_edges_y(st, dp, 0);
  layout_image_size(b, idx, bw, fixed_h, avail, edges_x, edges_y, &iw, &ih);
  int loaded = n->image.bytes || n->image.load;
  int filled = (st->flags & STYLE_BG) && st->bg != STYLE_TRANSPARENT;
  if (loaded && (filled || st->shadows.count || border)) {
    int rect = layout_add_rect(b, bx, by, iw, ih, filled ? st->bg : STYLE_TRANSPARENT,
                               radius, border, border_color);
    b->scene.rect[rect].shadows = css_outer_shadows(st);
  }
  int hidden =
      n->image.tinted == APP_IMAGE_TINT_CURRENT && box->color == STYLE_TRANSPARENT;
  if (loaded && !hidden) {
    if (b->scene.nimage >= MAX_IMAGE) {
      bundle_fatal("too many images");
    }
    app_room(&b->scene, APP_ROOM_IMAGE, b->scene.nimage + 1);
    int inset = border * 2 < iw && border * 2 < ih ? border : 0;
    AppImage *image = &b->scene.image[b->scene.nimage++];
    *image = n->image;
    image->owner_node = idx + 1;
    image->html = st->html;
    image->object_fit = st->object_fit;
    image->object_x = st->object_x + 50;
    image->object_y = st->object_y + 50;
    image->x = bx + inset + (int)roundf(image->frame_x);
    image->y = by + inset + (int)roundf(image->frame_y);
    image->w = iw - inset * 2;
    image->h = ih - inset * 2;
    image->radius = radius > inset ? radius - inset : 0;
    if (image->tinted == APP_IMAGE_TINT_CURRENT) {
      image->tinted = 1;
      image->tint = box->color;
    }
    layout_paint(b, PaintImage, b->scene.nimage - 1);
  } else if (!loaded) {
    layout_add_rect(b, bx, by, iw, ih, (st->flags & STYLE_BG) ? st->bg : 0x444444,
                    radius, border, border_color);
  }
  n->x = bx;
  n->y = by;
  n->w = iw;
  n->h = ih;
  layout_register_gestures(b, n);
  return by + ih + mb;
}
