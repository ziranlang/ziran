#include "outline.h"
#include "../../app.h"
#include <string.h>
#include <strings.h>
#include <math.h>

static int equal(const char *a, const char *b) {
  return !strcasecmp(a, b);
}

int css_outline_declaration(const char *p, const char *text, Style *s,
                            const Style *parent, const CssNumericContext *ctx) {
  int whole = equal(p, "outline"), kind = equal(p, "outline-width")   ? 1
                                          : equal(p, "outline-style") ? 2
                                          : equal(p, "outline-color") ? 4
                                                                      : 0;
  if (!whole && !kind) {
    return 0;
  }
  Style next = *s;
  CssOutline *o = &next.outline_css;
  int mask = whole ? 7 : kind;
  int inherit = equal(text, "inherit"),
      reset = equal(text, "initial") || equal(text, "unset") || equal(text, "revert") ||
              equal(text, "revert-layer");
  if (inherit || reset) {
    CssOutline from = inherit && parent ? parent->outline_css : (CssOutline){0};
    if (mask & 1) {
      o->width = (from.set & 1) ? from.width : 3;
    }
    if (mask & 2) {
      o->style = from.style;
    }
    if (mask & 4) {
      o->color = (inherit && parent && (!(from.set & 4) || from.current))
                     ? (uint32_t)parent->color
                     : from.color;
      o->current = !(inherit && parent);
    }
  } else {
    Style border = {0};
    const char *property = whole       ? "border"
                           : kind == 1 ? "border-width"
                           : kind == 2 ? "border-style"
                                       : "border-color";
    char token[4][512];
    int count = css_value_parts(text, token, 4, 0);
    if (count < 1 || (!whole && count != 1)) {
      return -1;
    }
    if (css_border_declaration(property, text, &border, parent, ctx) != 1) {
      return -1;
    }
    if (mask & 1) {
      o->width = border.edge_width[0];
    }
    if (mask & 2) {
      o->style = border.border_css.style[0];
      if (o->style == CSS_BORDER_HIDDEN) {
        return -1;
      }
    }
    if (mask & 4) {
      o->current = (border.border_css.current_color & 1) != 0;
      o->color = border.edge_color[0];
      if (whole && !(border.edge_color_set & 1)) {
        o->current = 1;
      }
    }
  }
  o->set |= mask;
  next.outline = o->style > CSS_BORDER_HIDDEN ? ((o->set & 1) ? o->width : 3) : 0;
  next.outline_color = (!(o->set & 4) || o->current) ? next.color : o->color;
  next.flags |= STYLE_OUTLINE;
  *s = next;
  return 1;
}

int css_outline_prepare(const Style *s, int w, int h, unsigned long current,
                        AppRect *out) {
  const CssOutline *o = &s->outline_css;
  if (!(o->set & 2) || !s->outline || w <= 0 || h <= 0) {
    return 0;
  }
  int pad = s->outline + s->outline_offset;
  int ow = w + 2 * pad, oh = h + 2 * pad;
  if (ow <= 0 || oh <= 0) {
    return 0;
  }
  Style border = {0};
  border.flags = STYLE_BORDER | STYLE_BORDER_COLOR;
  border.border = s->outline;
  border.border_color = (!(o->set & 4) || o->current) ? current : o->color;
  border.border_css.style_set = 15;
  memset(border.border_css.style, o->style, 4);
  CssBorderPaint original;
  css_border_prepare(s, w, h, current, &original);
  border.border_css.radius_set = 15;
  border.border_css.shape_set = s->border_css.shape_set;
  memcpy(border.border_css.shape, s->border_css.shape, sizeof border.border_css.shape);
  for (int i = 0; i < 8; i++) {
    border.border_css.radius[i] =
        original.radius[i] > 0 ? fmaxf(0, original.radius[i] + pad) : 0;
  }
  *out = (AppRect){.x = -pad,
                   .y = -pad,
                   .w = ow,
                   .h = oh,
                   .color = STYLE_TRANSPARENT,
                   .outline = (unsigned char)s->outline,
                   .outline_offset = s->outline_offset};
  css_border_prepare(&border, ow, oh, current, &out->css_box);
  return 1;
}
