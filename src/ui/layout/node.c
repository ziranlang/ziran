#include "internal.h"
#include "../../accessibility.h"
#include "../svg.h"
#include "../scene3d.h"
#include <stdlib.h>
#include <string.h>

static int layout_node_inner(Bundle *b, int idx, int x, int y, int avail,
                             unsigned long inh_color, int inh_size, int inh_font,
                             int inh_weight, int inh_italic, LayoutContents *content) {
  Node *n = &b->node[idx];
  Style *st = &b->style[n->style_id];
  int dm, dp, ds;
  int mt, mr, mb, ml;
  int pt, pr, pb, pl;
  int size, kind, fixed_h;
  int font, weight, italic;
  int has_height = (st->flags & STYLE_HEIGHT) && st->height_mode == STYLE_PX;
  unsigned long color;
  int bx, by, bw, cx, cy, cw;
  int bgrect = -1;
  if ((n->dialog_open || n->popover_open) && b->overlay_root != idx + 1) {
    return y;
  }
  int radius = (st->flags & STYLE_RADIUS) ? st->radius : 0;
  int border = (st->flags & STYLE_BORDER) ? st->border : 0;
  unsigned long border_color = (st->flags & STYLE_BORDER_COLOR) ? st->border_color : 0;

  if (n->when_len && !bundle_eval(b, b->whenpool + n->when_off, n->when_len)) {
    return y;
  }

  /* The enclosing block paints inline text in its own line boxes. */
  if (n->kind == NODE_TEXT || layout_node_kind(b, n) == ELEM_INLINE) {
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

  fixed_h = layout_resolve_height(st);

  if (kind == ELEM_NONE ||
      ((st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_NONE)) {
    return y;
  }
  if (n->when_len && !bundle_eval(b, b->whenpool + n->when_off, n->when_len)) {
    return y;
  }
  bx = x + ml;
  by = y + mt;
  bw = layout_resolve_width(st, avail, ml + mr);
  if (bw < 0) {
    bw = 0;
  }
  cx = bx + pl;
  cy = by + pt;
  cw = bw - pl - pr;
  if (cw < 0) {
    cw = 0;
  }

  if (kind == ELEM_EACH) {
    int count = 0, outer = b->iter, cy2 = cy;
    for (int i = 0; i < n->nsem; i++) {
      if (n->sem[i].key == SEM_EACH_COUNT && n->sem[i].type == SEM_CODE) {
        count = bundle_eval(b, b->whenpool + n->sem[i].code_off, n->sem[i].code_len);
      }
    }
    if (count < 0) {
      count = 0;
    }
    for (int i = 0; i < count; i++) {
      b->iter = i;
      for (int k = 0; k < n->nkids; k++) {
        if (layout_node_visible(b, n->kids[k])) {
          cy2 = layout_node(b, n->kids[k], cx, cy2, cw, color, size, font, weight,
                            italic);
        }
      }
    }
    b->iter = outer;
    n->x = bx;
    n->y = by;
    n->w = bw;
    n->h = has_height ? fixed_h : (cy2 - by + pb);
    if (n->h < 0) {
      n->h = 0;
    }
    return by + n->h + mb;
  }

  if (kind == ELEM_BR) {
    n->x = bx;
    n->y = by;
    n->w = bw;
    n->h = platform_text_height(font, size, weight, italic) + 2;
    return by + n->h + mb;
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
  if (kind == ELEM_SHAPE) {
    bundle_fatal("SVG shape outside svg");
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
    return layout_button(b, idx, &box);
  }

  if (((st->flags & STYLE_BG) && st->bg != STYLE_TRANSPARENT) || st->shadows.count) {
    bgrect = layout_add_rect(b, bx, by, bw, 0,
                             (st->flags & STYLE_BG) ? st->bg : STYLE_TRANSPARENT,
                             radius, border, border_color);
  } else if (border) {
    bgrect = layout_add_rect(b, bx, by, bw, 0, STYLE_TRANSPARENT, radius, border,
                             border_color);
  }

  if (bgrect >= 0) {
    b->scene.rect[bgrect].shadows = st->shadows;
  }

  content->from = layout_scene_mark(b);
  if ((st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_FLEX) {
    if (st->direction == FLEX_COLUMN) {
      layout_flex_column(b, n, st, bx, by, bw, cw, cy, color, size, font, weight,
                         italic, has_height ? fixed_h : -1);
    } else {
      layout_flex_row(b, n, st, bx, by, bw, cw, cy, color, size, font, weight, italic,
                      has_height ? fixed_h : -1);
    }
    n->h = layout_limit_height(st, n->h);
    if (bgrect >= 0) {
      b->scene.rect[bgrect].h = n->h;
    }
    content->to = layout_scene_mark(b);
    layout_register_gestures(b, n);
    return by + n->h + mb;
  }

  if (kind == ELEM_ROW) {
    int kids[BUNDLE_MAX_KIDS];
    int nk = 0;
    int slotw;
    int maxbottom = cy;
    int xcur = cx;

    for (int i = 0; i < n->nkids; i++) {
      if (layout_node_visible(b, n->kids[i])) {
        kids[nk++] = n->kids[i];
      }
    }
    slotw = nk ? cw / nk : cw;
    for (int i = 0; i < nk; i++) {
      int bottom =
          layout_node(b, kids[i], xcur, cy, slotw, color, size, font, weight, italic);
      if (bottom > maxbottom) {
        maxbottom = bottom;
      }
      xcur += slotw;
    }
    n->x = bx;
    n->y = by;
    n->w = bw;
    n->h = has_height ? fixed_h : (maxbottom - by + pb);
    if (n->h < 0) {
      n->h = 0;
    }
    n->h = layout_limit_height(st, n->h);
    if (bgrect >= 0) {
      b->scene.rect[bgrect].h = n->h;
    }
    content->to = layout_scene_mark(b);
    layout_register_gestures(b, n);
    return by + n->h + mb;
  }

  cy = layout_node_text(b, n, cw, &box);
  for (int i = 0; i < n->nkids; i++) {
    cy = layout_node(b, n->kids[i], cx, cy, cw, color, size, font, weight, italic);
  }

  n->x = bx;
  n->y = by;
  n->w = bw;
  n->h = has_height ? fixed_h : (cy - by + pb);
  n->h = layout_limit_height(st, n->h);
  if (n->h < 0) {
    n->h = 0;
  }
  if (bgrect >= 0) {
    b->scene.rect[bgrect].h = n->h;
  }
  content->to = layout_scene_mark(b);
  layout_register_gestures(b, n);
  return by + n->h + mb;
}

static int containing_height = -1;

int layout_node(Bundle *b, int idx, int x, int y, int avail, unsigned long color,
                int size, int font, int weight, int italic) {
  Node *n = &b->node[idx];
  int kind = layout_node_kind(b, n);
  Style *style = &b->style[n->style_id], saved = *style;
  int parent_height = b->overlay_root == idx + 1 ? b->scene.h : containing_height,
      outer_height = containing_height,
      percent = (style->flags & STYLE_HEIGHT) && style->height_mode == STYLE_PERCENT;
  if (percent && parent_height >= 0) {
    style->height_mode = STYLE_PX;
    style->height =
        (short)layout_limit_height(style, parent_height * saved.height / 100);
  }
  if ((style->flags & STYLE_HEIGHT) && style->height_mode == STYLE_PX) {
    int dm, dp, ds;
    layout_elem_defaults(n->tag, &dm, &dp, &ds);
    int padding =
        (style->flags & STYLE_PADDING) ? style->padding[0] + style->padding[2] : dp * 2;
    int height = layout_limit_height(style, style->height);
    containing_height = height > padding ? height - padding : 0;
  } else {
    containing_height = -1;
  }
  int group = style->opacity_set && style->opacity < 1 && layout_node_visible(b, idx);
  if (group) {
    layout_paint(b, PaintOpacityBegin, (int)(style->opacity * 65535 + 0.5f));
  }
  int first_paint = b->scene.npaint;
  int hit = -1;
  if ((n->event != 0xffff || n->pointer_event[0] != 0xffff ||
       n->context_event != 0xffff) &&
      kind != ELEM_NONE && kind != ELEM_BUTTON && kind != ELEM_INPUT &&
      kind != ELEM_SHAPE && kind != ELEM_OBJECT3D && kind != ELEM_INLINE &&
      layout_node_visible(b, idx)) {
    /* The surface sits behind its descendants in hit order. It paints
     * nothing and does not turn a container into a keyboard button. */
    hit = b->scene.nbutton;
    layout_add_button(b, 0, 0, 0, 0, 0, NULL, n->event, idx, 9, 0, 0, 0, 0, 0, 0, 0, 0);
  }
  LayoutContents content = {layout_scene_mark(b), layout_scene_mark(b)};
  int bottom = layout_node_inner(b, idx, x, y, avail, color, size, font, weight, italic,
                                 &content);
  containing_height = outer_height;
  if (percent) {
    style->height_mode = saved.height_mode;
    style->height = saved.height;
  }
  layout_scroll_contents(b, idx, content);
  if ((style->overflow_x != OVERFLOW_VISIBLE ||
       style->overflow_y != OVERFLOW_VISIBLE) &&
      layout_node_visible(b, idx)) {
    /* An element's own background, border and shadow remain outside its
     * content clip. Descendant paint commands keep any narrower clip. */
    if (first_paint < b->scene.npaint &&
        ((kind == ELEM_BUTTON && b->scene.paint[first_paint].kind == PaintButton) ||
         (b->scene.paint[first_paint].kind == PaintRect &&
          (((style->flags & STYLE_BG) && style->bg != STYLE_TRANSPARENT) ||
           style->shadows.count || style->border)))) {
      first_paint++;
    }
    layout_clip_contents(b, idx, first_paint);
  }
  if (hit >= 0) {
    AppButton *surface = &b->scene.button[hit];
    surface->x = n->x;
    surface->y = n->y;
    surface->w = n->w;
    surface->h = n->h;
  }
  if (group) {
    if (b->scene.npaint > first_paint) {
      layout_paint(b, PaintOpacityEnd, 0);
    } else {
      b->scene.npaint--;
    }
  }
  return bottom;
}

void bundle_layout_all(Bundle *b) {
  int y = 0;

  for (int i = 0; i < b->nlines; i++) {
    free(b->linepool[i]);
  }

  b->scene.ntext = 0;
  b->scene.nbutton = 0;
  b->scene.nrect = 0;
  b->scene.nimage = 0;
  b->scene.npaint = 0;
  b->scene.nfontstacks = b->nfontstacks;
  memcpy(b->scene.fontstack_len, b->fontstack_len, sizeof b->scene.fontstack_len);
  memcpy(b->scene.fontstacks, b->fontstacks, sizeof b->scene.fontstacks);
  b->nlines = 0;
  a11y_layout_changed();
  for (int i = 0; i < b->nnode; i++) {
    b->node[i].clipped = 0;
  }
  int outer_height = containing_height;
  containing_height = b->scene.h;
  for (int i = 0; i < b->nrootkids; i++) {
    y = layout_node(b, b->rootkids[i], 0, y, b->scene.w, 0xFFFFFF, 16, 0, 0, 0);
  }
  containing_height = outer_height;
}
