#include "border.h"
#include "inset_shadow.h"
#include "internal.h"
#include "gradient.h"
#include "background.h"
#include "../../app.h"
#include <math.h>
#include <strings.h>

static const char *const styles[] = {"none",   "hidden", "dotted", "dashed", "solid",
                                     "double", "groove", "ridge",  "inset",  "outset"};

static unsigned char effective_style(const Style *s, int side) {
  return (s->border_css.style_set & (1u << side)) ? s->border_css.style[side]
         : ((s->flags & STYLE_BORDER) || (s->edge_width_set & (1u << side)))
             ? CSS_BORDER_SOLID
             : CSS_BORDER_NONE;
}

int css_border_width(const Style *style, int side) {
  if (effective_style(style, side) <= CSS_BORDER_HIDDEN) {
    return 0;
  }
  return (style->edge_width_set & (1u << side)) ? style->edge_width[side]
         : (style->flags & STYLE_BORDER)        ? style->border
                                                : 3;
}

static unsigned long effective_color(const Style *s, int side, unsigned long current) {
  return (s->border_css.current_color & (1u << side)) ? current
         : (s->edge_color_set & (1u << side))         ? s->edge_color[side]
         : (s->flags & STYLE_BORDER_COLOR)            ? s->border_color
                                                      : current;
}

static int line_color(const char *text, const Style *style, const Style *parent,
                      unsigned long *out) {
  u32 color;
  unsigned alpha;
  if (!css_color(text, style, parent, &color, &alpha)) {
    return 0;
  }
  *out = style_background_color(color, alpha);
  return 1;
}

static int line_style(const char *text) {
  for (unsigned i = 0; i < sizeof styles / sizeof *styles; i++) {
    if (!strcasecmp(text, styles[i])) {
      return (int)i;
    }
  }
  return -1;
}

static int dimension(const char *text, const CssNumericContext *ctx, float *out,
                     int percent) {
  CssNumeric n;
  if (!css_numeric_read(text, ctx, &n) || n.value < 0 || n.value > 32767 ||
      !(n.unit == CSS_NUM_PX || (n.unit == CSS_NUM_NUMBER && n.value == 0) ||
        (percent && n.unit == CSS_NUM_PERCENT))) {
    return -1;
  }
  *out = (float)n.value;
  return n.unit == CSS_NUM_PERCENT;
}

static int line_width(const char *text, const CssNumericContext *ctx,
                      unsigned char *out) {
  float width;
  if (!strcasecmp(text, "thin")) {
    width = 1;
  } else if (!strcasecmp(text, "medium")) {
    width = 3;
  } else if (!strcasecmp(text, "thick")) {
    width = 5;
  } else if (dimension(text, ctx, &width, 0) < 0 || width > 255) {
    return 0;
  }
  *out = (unsigned char)lroundf(width);
  return 1;
}

static int order(int count, int side) {
  if (count == 1) {
    return 0;
  }
  if (count == 2) {
    return side % 2;
  }
  if (count == 3) {
    return side == 3 ? 1 : side;
  }
  return side;
}

/* Block/inline axes use the same mapping as logical box declarations. */
static int edge(const Style *s, int axis, int end) {
  int first = axis ? (!s->writing_mode                               ? 0
                      : s->writing_mode == 1 || s->writing_mode == 3 ? 1
                                                                     : 3)
              : !s->writing_mode
                  ? (s->text_direction ? 1 : 3)
                  : ((s->text_direction != (s->writing_mode == 4)) ? 2 : 0);
  return end ? (first + 2) % 4 : first;
}

static int corner(int a, int b) {
  if ((a == 0 && b == 3) || (b == 0 && a == 3)) {
    return 0;
  }
  if ((a == 0 && b == 1) || (b == 0 && a == 1)) {
    return 1;
  }
  if ((a == 2 && b == 1) || (b == 2 && a == 1)) {
    return 2;
  }
  return 3;
}

static unsigned radius_mask(const char *p, const Style *s) {
  static const char *const names[] = {
      "border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius",
      "border-bottom-left-radius"};
  for (int i = 0; i < 4; i++) {
    if (!strcasecmp(p, names[i])) {
      return 1u << i;
    }
  }
  static const char *const logical[] = {
      "border-start-start-radius", "border-start-end-radius", "border-end-start-radius",
      "border-end-end-radius"};
  for (int i = 0; i < 4; i++) {
    if (!strcasecmp(p, logical[i])) {
      return 1u << corner(edge(s, 1, i / 2), edge(s, 0, i % 2));
    }
  }
  static const char *const pairs[] = {
      "border-top-radius",          "border-right-radius",
      "border-bottom-radius",       "border-left-radius",
      "border-block-start-radius",  "border-block-end-radius",
      "border-inline-start-radius", "border-inline-end-radius"};
  static const unsigned masks[] = {3, 6, 12, 9};
  for (int i = 0; i < 8; i++) {
    if (!strcasecmp(p, pairs[i])) {
      return masks[i < 4 ? i : edge(s, i < 6, i % 2)];
    }
  }
  return 0;
}

int css_border_corner_sequence(const char *p, const Style *s, int seq[4]) {
  if (!strcasecmp(p, "border-radius")) {
    for (int i = 0; i < 4; i++) {
      seq[i] = i;
    }
    return 4;
  }
  static const char *const pairs[] = {
      "border-top-radius",          "border-right-radius",
      "border-bottom-radius",       "border-left-radius",
      "border-block-start-radius",  "border-block-end-radius",
      "border-inline-start-radius", "border-inline-end-radius"};
  static const int physical[4][2] = {{0, 1}, {1, 2}, {3, 2}, {0, 3}};
  for (int i = 0; i < 8; i++) {
    if (!strcasecmp(p, pairs[i])) {
      if (i < 4) {
        seq[0] = physical[i][0];
        seq[1] = physical[i][1];
      } else if (i < 6) {
        for (int j = 0; j < 2; j++) {
          seq[j] = corner(edge(s, 1, i % 2), edge(s, 0, j));
        }
      } else {
        for (int j = 0; j < 2; j++) {
          seq[j] = corner(edge(s, 1, j), edge(s, 0, i % 2));
        }
      }
      return 2;
    }
  }
  unsigned mask = radius_mask(p, s);
  for (int i = 0; i < 4; i++) {
    if (mask & (1u << i)) {
      seq[0] = i;
      return 1;
    }
  }
  return 0;
}

static unsigned style_mask(const char *p, const Style *s, int *two) {
  *two = 0;
  static const char *const names[] = {"border-top-style", "border-right-style",
                                      "border-bottom-style", "border-left-style"};
  for (int i = 0; i < 4; i++) {
    if (!strcasecmp(p, names[i])) {
      return 1u << i;
    }
  }
  static const char *const logical[] = {
      "border-block-start-style", "border-block-end-style", "border-inline-start-style",
      "border-inline-end-style"};
  for (int i = 0; i < 4; i++) {
    if (!strcasecmp(p, logical[i])) {
      return 1u << edge(s, i < 2, i % 2);
    }
  }
  if (!strcasecmp(p, "border-inline-style") || !strcasecmp(p, "border-block-style")) {
    *two = !strcasecmp(p, "border-block-style") ? 2 : 1;
    return (1u << edge(s, *two == 2, 0)) | (1u << edge(s, *two == 2, 1));
  }
  return !strcasecmp(p, "border-style") ? 15 : 0;
}

static int border_color_declaration(const char *p, const char *text, Style *out,
                                    const Style *parent) {
  int all = !strcasecmp(p, "border-color"), side = -1;
  static const char *const names[] = {"border-top-color", "border-right-color",
                                      "border-bottom-color", "border-left-color"};
  for (int i = 0; i < 4; i++) {
    if (!strcasecmp(p, names[i])) {
      side = i;
    }
  }
  if (!all && side < 0) {
    return 0;
  }
  Style next = *out;
  int inherit = !strcasecmp(text, "inherit");
  int reset = !strcasecmp(text, "initial") || !strcasecmp(text, "unset") ||
              !strcasecmp(text, "revert") || !strcasecmp(text, "revert-layer");
  char tokens[10][512];
  int count = css_value_parts(text, tokens, 10, 0);
  if (count < 1 || count > (all ? 4 : 1)) {
    return -1;
  }
  for (int i = 0; i < 4; i++) {
    if (all || side == i) {
      unsigned bit = 1u << i;
      unsigned long color = 0;
      const char *v = tokens[all ? order(count, i) : 0];
      int current = reset || !strcasecmp(v, "currentcolor");
      if (inherit) {
        color = parent
                    ? effective_color(parent, i,
                                      (parent->flags & STYLE_COLOR) ? parent->color : 0)
                    : 0;
      } else if (!current && !line_color(v, out, parent, &color)) {
        return -1;
      }
      next.edge_color[i] = color;
      next.edge_color_set |= bit;
      next.border_css.current_color =
          (next.border_css.current_color & ~bit) | (current ? bit : 0);
      if (all && i == 0) {
        next.border_color = color;
        next.flags |= STYLE_BORDER_COLOR;
      }
    }
  }
  *out = next;
  return 1;
}

int css_border_declaration(const char *p, const char *text, Style *out,
                           const Style *parent, const CssNumericContext *ctx) {
  int color_result = border_color_declaration(p, text, out, parent);
  if (color_result) {
    return color_result;
  }
  int all = !strcasecmp(p, "border-radius"), two;
  unsigned mask = all ? 15 : radius_mask(p, out);
  unsigned sm = style_mask(p, out, &two);
  int widths = !strcasecmp(p, "border-width");
  int shorthand = !strcasecmp(p, "border");
  int side = -1;
  static const char *const side_names[] = {"border-top", "border-right",
                                           "border-bottom", "border-left"};
  for (int i = 0; i < 4; i++) {
    if (!strcasecmp(p, side_names[i])) {
      side = i;
      shorthand = 1;
    }
  }
  if (!mask && !sm && !widths && !shorthand) {
    return 0;
  }
  Style next = *out;
  int inherit = !strcasecmp(text, "inherit"),
      reset = !strcasecmp(text, "initial") || !strcasecmp(text, "unset") ||
              !strcasecmp(text, "revert") || !strcasecmp(text, "revert-layer");
  Style zero = {0};
  const Style *from = inherit && parent ? parent : &zero;
  if (inherit || reset) {
    if (mask) {
      int dest[4], source[4];
      int n = css_border_corner_sequence(p, out, dest);
      css_border_corner_sequence(p, from, source);
      for (int q = 0; q < n; q++) {
        int i = dest[q], j = source[q];
        for (int k = 0; k < 2; k++) {
          unsigned d = 1u << (2 * i + k), f = 1u << (2 * j + k);
          next.border_css.radius[2 * i + k] =
              inherit ? ((from->border_css.radius_set & (1u << j))
                             ? from->border_css.radius[2 * j + k]
                             : from->radius)
                      : 0;
          next.border_css.percent = (next.border_css.percent & ~d) |
                                    (inherit && (from->border_css.percent & f) ? d : 0);
        }
      }
      next.border_css.radius_set |= mask;
    } else if (sm) {
      int source_two;
      unsigned source = style_mask(p, from, &source_two);
      for (int i = 0; i < 4; i++) {
        if (sm & (1u << i)) {
          int j = i;
          if (two) {
            j = edge(from, two == 2, i != edge(out, two == 2, 0));
          } else if (sm != 15) {
            j = 0;
            while (j < 4 && !(source & (1u << j))) {
              j++;
            }
          }
          next.border_css.style[i] =
              inherit && j < 4 ? effective_style(from, j) : CSS_BORDER_NONE;
        }
      }
      next.border_css.style_set |= sm;
    } else {
      if (side < 0) {
        next.border = inherit ? from->border : 0;
        next.flags = (next.flags & ~(unsigned)STYLE_BORDER) |
                     (inherit ? (from->flags & STYLE_BORDER) : 0);
        if (shorthand) {
          next.border_color = from->border_color;
          next.flags = (next.flags & ~(unsigned)STYLE_BORDER_COLOR) |
                       (from->flags & STYLE_BORDER_COLOR);
        }
      }
      for (int i = 0; i < 4; i++) {
        if (side < 0 || side == i) {
          next.edge_width[i] =
              inherit ? ((from->edge_width_set & (1u << i)) ? from->edge_width[i]
                                                            : from->border)
                      : 3;
          next.edge_width_set |= 1u << i;
          if (shorthand) {
            next.edge_color[i] =
                effective_color(from, i, (from->flags & STYLE_COLOR) ? from->color : 0);
            next.edge_color_set |= 1u << i;
            next.border_css.current_color &= ~(1u << i);
            next.border_css.style[i] =
                inherit ? effective_style(from, i) : CSS_BORDER_NONE;
            next.border_css.style_set |= 1u << i;
          }
        }
      }
    }
    *out = next;
    return 1;
  }
  char tokens[10][512];
  int count = css_value_parts(text, tokens, 10, mask != 0);
  if (!count) {
    return -1;
  }
  if (mask) {
    int split = count;
    for (int i = 0; i < count; i++) {
      if (!strcmp(tokens[i], "/")) {
        if (split != count) {
          return -1;
        }
        split = i;
      }
    }
    int ny = split == count ? split : count - split - 1;
    int seq[4], corners = css_border_corner_sequence(p, out, seq);
    int slash = split != count;
    if (split < 1 || split > (all ? 4 : 2) || ny < 1 || ny > (all ? 4 : 2) ||
        (corners == 1 && slash && (split != 1 || ny != 1))) {
      return -1;
    }
    float v[10];
    int pc[10];
    for (int i = 0; i < count; i++) {
      if (i != split || !slash) {
        pc[i] = dimension(tokens[i], ctx, &v[i], 1);
        if (pc[i] < 0) {
          return -1;
        }
      }
    }
    for (int q = 0; q < corners; q++) {
      int i = seq[q];
      int x = all ? order(split, i) : corners == 1 ? 0 : q < split ? q : 0;
      int y = slash ? split + 1 +
                          (all            ? order(ny, i)
                           : corners == 1 ? 0
                           : q < ny       ? q
                                          : 0)
              : corners == 1 ? split - 1
                             : x;
      next.border_css.radius[2 * i] = v[x];
      next.border_css.radius[2 * i + 1] = v[y];
      unsigned bits = 3u << (2 * i);
      next.border_css.percent = (next.border_css.percent & ~bits) |
                                ((unsigned)pc[x] << (2 * i)) |
                                ((unsigned)pc[y] << (2 * i + 1));
    }
    next.border_css.radius_set |= mask;
    if (all && count == 1 && !pc[0] && v[0] <= 255) {
      next.radius = (unsigned char)lroundf(v[0]);
      next.flags |= STYLE_RADIUS;
    }
  } else if (sm) {
    if (count > (two ? 2 : sm == 15 ? 4 : 1)) {
      return -1;
    }
    int values[4];
    for (int i = 0; i < count; i++) {
      values[i] = line_style(tokens[i]);
      if (values[i] < 0) {
        return -1;
      }
    }
    for (int i = 0; i < 4; i++) {
      if (sm & (1u << i)) {
        next.border_css.style[i] =
            (unsigned char)values[two ? (i == edge(out, two == 2, 0) ? 0 : count - 1)
                                  : sm == 15 ? order(count, i)
                                             : 0];
      }
    }
    next.border_css.style_set |= sm;
  } else if (widths) {
    if (count > 4) {
      return -1;
    }
    unsigned char values[4];
    for (int i = 0; i < count; i++) {
      if (!line_width(tokens[i], ctx, &values[i])) {
        return -1;
      }
    }
    for (int i = 0; i < 4; i++) {
      next.edge_width[i] = values[order(count, i)];
    }
    next.edge_width_set = 15;
    next.border = values[0];
    next.flags |= STYLE_BORDER;
  } else {
    unsigned char width = 3;
    int pattern = CSS_BORDER_NONE, got_width = 0, got_style = 0, got_color = 0;
    unsigned long color = 0;
    for (int i = 0; i < count; i++) {
      int style = line_style(tokens[i]);
      unsigned char w;
      if (style >= 0 && !got_style) {
        pattern = style;
        got_style = 1;
      } else if (line_width(tokens[i], ctx, &w) && !got_width) {
        width = w;
        got_width = 1;
      } else if (!strcasecmp(tokens[i], "currentcolor") && !got_color) {
        got_color = 2;
      } else if (!got_color && line_color(tokens[i], out, parent, &color)) {
        got_color = 1;
      } else {
        return -1;
      }
    }
    for (int i = 0; i < 4; i++) {
      if (side < 0 || side == i) {
        next.edge_width[i] = width;
        next.edge_width_set |= 1u << i;
        next.border_css.style[i] = (unsigned char)pattern;
        next.border_css.style_set |= 1u << i;
        next.border_css.current_color = (next.border_css.current_color & ~(1u << i)) |
                                        (got_color != 1 ? 1u << i : 0);
        if (got_color) {
          next.edge_color[i] = color;
          next.edge_color_set |= 1u << i;
        } else {
          next.edge_color_set &= ~(1u << i);
        }
      }
    }
    if (side < 0) {
      next.border = pattern <= CSS_BORDER_HIDDEN ? 0 : width;
      next.flags |= STYLE_BORDER;
      next.border_color = color;
      if (got_color) {
        next.flags |= STYLE_BORDER_COLOR;
      } else {
        next.flags &= ~(unsigned)STYLE_BORDER_COLOR;
      }
    }
  }
  *out = next;
  return 1;
}

void css_border_radii(const Style *s, int w, int h, float radius[8]) {
  for (int i = 0; i < 8; i++) {
    radius[i] = (s->border_css.radius_set & (1u << (i / 2))) ? s->border_css.radius[i]
                                                             : s->radius;
  }
  css_resolve_radii(radius, s->border_css.percent, w, h);
}

void css_resolve_radii(float radius[8], unsigned percent, int w, int h) {
  for (int i = 0; i < 8; i++) {
    if (percent & (1u << i)) {
      radius[i] = (float)(radius[i] * (double)(i % 2 ? h : w) / 100);
    }
  }
  /* Round only the final radius. A float scale turns a 99px radius on a
   * 28px circle into 13.999999px and defeats integral canvas drawing. */
  double factor = 1;
  float sums[] = {radius[0] + radius[2], radius[6] + radius[4], radius[1] + radius[7],
                  radius[3] + radius[5]};
  for (int i = 0; i < 4; i++) {
    if (sums[i] > 0) {
      factor = fmin(factor, (double)(i < 2 ? w : h) / sums[i]);
    }
  }
  for (int i = 0; i < 8; i++) {
    radius[i] = (float)(radius[i] * factor);
  }
}

void css_border_prepare(const Style *s, int w, int h, unsigned long current,
                        CssBorderPaint *out) {
  memset(out, 0, sizeof *out);
  out->active = s->border_css.radius_set || s->border_css.style_set ||
                s->border_css.current_color || s->border_css.shape_set ||
                s->background_css.set || s->background_gradient;
  for (int i = 0; i < s->shadows.count; i++) {
    if (s->shadows.layers[i].inset) {
      out->inset.layers[out->inset.count++] = s->shadows.layers[i];
      out->active = 1;
    }
  }
  css_border_radii(s, w, h, out->radius);
  for (int i = 0; i < 4; i++) {
    out->style[i] = effective_style(s, i);
    out->width[i] = css_border_width(s, i);
    unsigned long color = effective_color(s, i, current);
    out->shape[i] = (s->border_css.shape_set & (1u << i)) ? s->border_css.shape[i] : 1;
    out->color[i] = style_argb(color);
  }
  css_background_prepare(s, w, h, out->width, &out->background);
}

BoxShadows css_outer_shadows(const Style *s) {
  BoxShadows outer = {0};
  for (int i = 0; i < s->shadows.count; i++) {
    if (!s->shadows.layers[i].inset) {
      outer.layers[outer.count++] = s->shadows.layers[i];
    }
  }
  return outer;
}

static void scale_length(CssNumeric *n, float s) {
  if (n->unit == CSS_NUM_PX) {
    n->value *= s;
  }
}

/* A border line covers whole pixels of the display, as browsers draw it: at 125 %
 * a 1px line is one pixel, not 1.25 pixels smeared over two rows. A line thinner
 * than a pixel keeps one. */
static float device_line(float width, float s) {
  if (!(width > 0)) {
    return width;
  }
  float line = floorf(width * s + .001f);
  return line < 1 ? 1 : line;
}

void css_border_scale(CssBorderPaint *p, CssGradient *g, float s) {
  for (int i = 0; i < 8; i++) {
    p->radius[i] *= s;
  }
  for (int i = 0; i < 4; i++) {
    float line = p->width[i], clip = p->background.clip[i];
    p->width[i] = device_line(line, s);
    /* The background meets the border's inner edge where it did before. */
    p->background.clip[i] = clip >= line && line > 0
                                ? p->width[i] + roundf((clip - line) * s)
                                : roundf(clip * s);
  }
  for (int i = 0; i < p->inset.count; i++) {
    BoxShadow *shadow = &p->inset.layers[i];
    short *lengths[] = {&shadow->x, &shadow->y, &shadow->blur, &shadow->spread};
    for (int k = 0; k < 4; k++) {
      *lengths[k] = (short)lroundf(*lengths[k] * s);
    }
  }
  for (int i = 0; i < 2; i++) {
    p->background.origin[i] *= s;
    p->background.area[i] *= s;
    p->background.size[i] *= s;
    p->background.offset[i] *= s;
    scale_length(&g->center[i], s);
    scale_length(&g->radius[i], s);
  }
  for (unsigned i = 0; i < g->count && i < CSS_GRADIENT_STOPS; i++) {
    scale_length(&g->stops[i].position, s);
    scale_length(&g->stops[i].hint, s);
  }
}

/* How much of the quarter pixel around X, Y lies in the box of W by H with corners
 * R, from its distance to the edge: a curve shades its pixels smoothly, as browsers
 * draw it, while an edge on whole pixels still gives 0 or 1. */
static float cover(float x, float y, float w, float h, const float r[8],
                   const float shape[4]) {
  float d = fmaxf(fmaxf(-x, x - w), fmaxf(-y, y - h));
  for (int c = 0; c < 4; c++) {
    float rx = r[2 * c], ry = r[2 * c + 1];
    float dx = (c == 0 || c == 3) ? rx - x : x - (w - rx);
    float dy = c < 2 ? ry - y : y - (h - ry);
    if (dx > 0 && dy > 0 && rx > 0 && ry > 0 && shape[c] < 24) {
      float u = dx / rx, v = dy / ry, e = shape[c] == 1 ? 2 : exp2f(shape[c]);
      float f = e == 2 ? u * u + v * v : powf(u, e) + powf(v, e);
      float slope = e == 2 ? 2 * hypotf(u / rx, v / ry)
                           : e * hypotf(powf(u, e - 1) / rx, powf(v, e - 1) / ry);
      if (slope > 0 && slope < 1e30f) {
        d = fmaxf(d, (f - 1) / slope);
      }
    }
  }
  return fminf(1, fmaxf(0, .5f - 2 * d));
}

/* Adds COLOR to SUMS for WEIGHT 64ths of a sample. */
static void add(unsigned sums[4], uint32_t color, unsigned weight) {
  unsigned alpha = (color >> 24) * weight;
  sums[3] += alpha;
  for (int i = 0; i < 3; i++) {
    sums[i] += ((color >> (8 * i)) & 255) * alpha;
  }
}

static uint32_t shade(uint32_t c, int light) {
  unsigned result = c & 0xff000000u;
  for (int shift = 0; shift <= 16; shift += 8) {
    unsigned v = (c >> shift) & 255;
    v = light ? v + (255 - v) / 3 : v * 2 / 3;
    result |= v << shift;
  }
  return result;
}

static uint32_t covered_pixel(uint32_t color, int premultiplied) {
  unsigned alpha = color >> 24;
  if (!alpha) {
    return 0;
  }
  if (!premultiplied || alpha == 255) {
    return color;
  }
  uint32_t value = alpha << 24;
  for (int shift = 0; shift <= 16; shift += 8) {
    value |= ((((color >> shift) & 255) * alpha + 127) / 255) << shift;
  }
  return value;
}

/* The color G above the color BG, both with their alpha in the high byte. */
static uint32_t over(uint32_t g, uint32_t bg) {
  unsigned a = g >> 24, ba = bg >> 24, oa = a + ba * (255 - a) / 255;
  uint32_t mixed = oa << 24;
  for (int shift = 0; shift <= 16; shift += 8) {
    mixed |= (oa ? (((g >> shift) & 255) * a +
                    ((bg >> shift) & 255) * ba * (255 - a) / 255) /
                       oa
                 : 0)
             << shift;
  }
  return mixed;
}

static uint32_t gradient_pixel(const CssBackgroundPaint *paint,
                               const CssGradientPaint *gradient, uint32_t bg, double x,
                               double y) {
  return over(css_background_sample(paint, gradient, x, y), bg);
}

/* The line down the middle of a rounded border: its sides, the centers and radii
 * of its corners, where each side and then the corner after it begin along the
 * line, and its length. Side I runs from corner I to corner I + 1. */
typedef struct {
  float side[4], center[8], radius[8], begin[8], length;
} MiddleLine;

/* The length of an elliptic arc that leaves a straight side at ANGLE 0, with the
 * radius ALONG in the side's direction and ACROSS it. */
static float arc(float along, float across, float angle) {
  float sum = 0;
  for (int i = 0; i < 12; i++) {
    float u = angle * (i + .5f) / 12;
    sum += hypotf(along * cosf(u), across * sinf(u));
  }
  return sum * angle / 12;
}

static void middle_line(MiddleLine *m, const AppRect *r) {
  const CssBorderPaint *b = &r->css_box;
  float *side = m->side;
  float inset[4];
  for (int i = 0; i < 4; i++) {
    /* Chromium places the path for thin square dots on whole pixels. */
    float width = b->width[i];
    inset[i] = b->style[i] == CSS_BORDER_DOTTED && (width == 1 || width == 3)
                   ? floorf(width / 2)
                   : width / 2;
  }
  side[0] = inset[0];
  side[1] = r->w - inset[1];
  side[2] = r->h - inset[2];
  side[3] = inset[3];
  for (int c = 0; c < 4; c++) {
    int left = c == 0 || c == 3, top = c < 2;
    float rx = fmaxf(0, b->radius[2 * c] - inset[left ? 3 : 1]);
    float ry = fmaxf(0, b->radius[2 * c + 1] - inset[top ? 0 : 2]);
    m->radius[2 * c] = rx;
    m->radius[2 * c + 1] = ry;
    m->center[2 * c] = left ? side[3] + rx : side[1] - rx;
    m->center[2 * c + 1] = top ? side[0] + ry : side[2] - ry;
  }
  m->length = 0;
  for (int i = 0; i < 4; i++) {
    int c = (i + 1) % 4;
    m->begin[2 * i] = m->length;
    m->length += fabsf(m->center[2 * c + i % 2] - m->center[2 * i + i % 2]);
    m->begin[2 * i + 1] = m->length;
    float rx = m->radius[2 * c], ry = m->radius[2 * c + 1], quarter = 1.57079633f;
    m->length += c % 2 ? arc(rx, ry, quarter) : arc(ry, rx, quarter);
  }
}

/* How far along the middle line the point X, Y of SIDE lies, starting at the top
 * left where the corner ends, and in D how far from the line. */
static float line_place(const MiddleLine *m, int side, float x, float y, float *d) {
  for (int c = 0; c < 4; c++) {
    float rx = m->radius[2 * c], ry = m->radius[2 * c + 1];
    if (rx <= 0 || ry <= 0) {
      continue;
    }
    float u = (c == 0 || c == 3 ? m->center[2 * c] - x : x - m->center[2 * c]) / rx;
    float v = (c < 2 ? m->center[2 * c + 1] - y : y - m->center[2 * c + 1]) / ry;
    if (u > 0 && v > 0) {
      *d = (u * u + v * v - 1) / (2 * hypotf(u / rx, v / ry));
      float begin = m->begin[2 * ((c + 3) % 4) + 1];
      return begin + (c % 2 ? arc(rx, ry, atan2f(u, v)) : arc(ry, rx, atan2f(v, u)));
    }
  }
  float from[] = {x - m->center[0], y - m->center[3], m->center[4] - x,
                  m->center[7] - y};
  *d = (side % 2 ? x : y) - m->side[side];
  float s = m->begin[2 * side] + from[side];
  return s - floorf(s / m->length) * m->length;
}

/* The gap that fits whole dashes into LENGTH, the one nearest GAP: Chrome's
 * SelectBestDashGap in platform/graphics/styled_stroke_data.cc. An open line
 * begins and ends with a dash. */
static float best_gap(float length, float dash, float gap, int closed) {
  float n = floorf((closed ? length : length + gap) / (dash + gap));
  if (!closed && n == 1) {
    return length - 2 * dash;
  }
  float fewer = (length - n * dash) / (closed ? n : n - 1);
  float more = (length - (n + 1) * dash) / (closed ? n + 1 : n);
  return more <= 0 || fabsf(fewer - gap) < fabsf(more - gap) ? fewer : more;
}

/* For square dots at integer widths Chrome absorbs leftover pixels in
 * the end gaps. Keep the interior on a fixed two-width pitch. */
static int square_dot(int width, int length, float s) {
  int pitch = 2 * width, remainder = length % pitch;
  int wide = width == 3 && !remainder;
  int end = width + wide;
  if (length < pitch) {
    return s < width || length > width + 1;
  }
  if (s < end || s >= length - end || length - pitch < width - 1) {
    return 1;
  }
  int shift = remainder < width ? -1 : remainder > width;
  if (wide) {
    shift = 1;
  }
  return s >= pitch + shift && s < length - end - (width - 1) &&
         fmodf(s - shift, pitch) < width;
}

/* Whether a dotted or dashed line of WIDTH and LENGTH covers the point S along it
 * and D across its middle, as DashEffectFromStrokeStyle lays it out: dashes of 2
 * widths with gaps of 1 (3 and 2 below 3px), round dots of the line's width a
 * width apart (square ones up to 3px), both spaced to fit the line. */
static int broken(int style, float width, float length, int closed, float s, float d) {
  if (style == CSS_BORDER_DOTTED && width > 3) {
    if (!closed) {
      s -= width / 2;
      /* At exactly two widths Chromium strokes one round-ended segment.
       * Shorter lines show only the first dot, clipped to the box. */
      if (length == 2 * width) {
        s -= fminf(width, fmaxf(0, s));
      }
    }
    if (length > 2 * width || (closed && length == 2 * width)) {
      float period = best_gap(length, width, width, closed) + width;
      s -= roundf(s / period) * period;
    }
    return s * s + d * d <= width * width / 4;
  }
  if (!closed && style == CSS_BORDER_DOTTED &&
      (width == 1 || width == 2 || width == 3)) {
    return square_dot((int)width, (int)length, s);
  }
  float dash = width, gap = width;
  if (style == CSS_BORDER_DASHED) {
    dash *= width >= 3 ? 2 : 3;
    gap *= width >= 3 ? 1 : 2;
  }
  if (length <= 2 * dash) {
    return 1;
  }
  float pair = 2 * dash + gap + (closed ? gap : 0);
  if (length <= pair) {
    dash *= length / pair;
    gap *= length / pair;
  } else if (style == CSS_BORDER_DASHED) {
    gap = best_gap(length, dash, gap, closed);
  }
  /* Chrome also keeps a whole dot at the far end of a thin dotted line. */
  return fmodf(s, dash + gap) < dash ||
         (!closed && style == CSS_BORDER_DOTTED && s >= length - width);
}

/* What the pixels at the edge of a box have in common. */
typedef struct {
  const AppRect *rect;
  float clipped[8], inner[8];
  int premultiplied;
  uint32_t inset;  /* what the inset shadows add to this pixel */
  MiddleLine line; /* of a rounded box, with length 0 for a square one */
} Edge;

/* Whether the dots or dashes of SIDE cover the point X, Y. Chrome strokes each
 * side of a square box (core/paint/box_border_painter.cc, DrawLineForBoxSide)
 * from corner to corner along its middle, and a rounded box along one closed
 * line (DrawCurvedDashedDottedBoxSide) that starts where the top left corner
 * ends. */
static int broken_at(const Edge *e, int side, float x, float y,
                     const float distances[4]) {
  const CssBorderPaint *b = &e->rect->css_box;
  float width = b->width[side];
  if (e->line.length > 0) {
    float d, s = line_place(&e->line, side, x, y, &d);
    return broken(b->style[side], width, e->line.length, 1, s, d);
  }
  return broken(b->style[side], width, side % 2 ? e->rect->h : e->rect->w, 0,
                side % 2 ? y : x, distances[side] - width / 2);
}

/* One pixel from four samples. INTERIOR counts those that show the background alone. */
static uint32_t edge_pixel(const Edge *e, int x, int y, uint32_t bg, int *interior) {
  const AppRect *r = e->rect;
  const CssBorderPaint *b = &r->css_box;
  const CssBackgroundPaint *bgpaint = &b->background;
  *interior = 0;
  unsigned sums[4] = {0};
  for (int sy = 0; sy < 2; sy++) {
    for (int sx = 0; sx < 2; sx++) {
      float px = x + (sx + .5f) / 2, py = y + (sy + .5f) / 2;
      float outer = cover(px, py, r->w, r->h, b->radius, b->shape);
      if (!outer) {
        continue;
      }
      float fill = fminf(outer, cover(px - bgpaint->clip[3], py - bgpaint->clip[0],
                                      r->w - bgpaint->clip[1] - bgpaint->clip[3],
                                      r->h - bgpaint->clip[0] - bgpaint->clip[2],
                                      e->clipped, b->shape));
      float hole =
          fminf(outer, cover(px - b->width[3], py - b->width[0],
                             r->w - b->width[1] - b->width[3],
                             r->h - b->width[0] - b->width[2], e->inner, b->shape));
      /* The sample's part on the border, then the part inside it. */
      unsigned part = (unsigned)lroundf((outer - hole) * 64),
               whole = (unsigned)lroundf(outer * 64);
      uint32_t color = fill >= outer ? bg : 0;
      if (part) {
        float distances[] = {py, r->w - px, r->h - py, px};
        int side = -1;
        float ratio = 1e30f;
        for (int i = 0; i < 4; i++) {
          if (b->width[i] > 0 && distances[i] / b->width[i] < ratio) {
            side = i;
            ratio = distances[i] / b->width[i];
          }
        }
        if (side >= 0) {
          float width = b->width[side];
          int style = b->style[side], on = 1;
          if (style == CSS_BORDER_DASHED || style == CSS_BORDER_DOTTED) {
            on = broken_at(e, side, px, py, distances);
            /* Square corners: same-colored sides of one style both draw there. */
            for (int k = 1; !on && !e->line.length && k < 4; k += 2) {
              int next = (side + k) % 4;
              if (distances[next] < b->width[next] && b->style[next] == style &&
                  b->color[next] == b->color[side]) {
                on = broken_at(e, next, px, py, distances);
              }
            }
          }
          if (style == CSS_BORDER_DOUBLE && width >= 3) {
            on = ratio <= 1.0f / 3 || ratio >= 2.0f / 3;
          }
          if (on) {
            uint32_t edge_color = b->color[side];
            if (style >= CSS_BORDER_GROOVE) {
              int light = side == 1 || side == 2;
              if (style == CSS_BORDER_OUTSET || style == CSS_BORDER_RIDGE) {
                light = !light;
              }
              if ((style == CSS_BORDER_GROOVE || style == CSS_BORDER_RIDGE) &&
                  ratio > .5f) {
                light = !light;
              }
              edge_color = shade(edge_color, light);
            }
            if (edge_color >> 24) {
              color = over(edge_color, color);
            }
          }
        }
        add(sums, color, part);
      }
      if (whole > part) {
        /* The background shows where its clip covers the hole. */
        unsigned shown = (unsigned)lroundf(fminf(hole, fill) * 64);
        shown = shown < whole - part ? shown : whole - part;
        *interior += hole == 1 && fill == 1;
        add(sums, e->inset >> 24 ? over(e->inset, bg) : bg, shown);
        add(sums, e->inset, whole - part - shown);
      }
    }
  }
  unsigned alpha = (sums[3] + 128) / 256;
  uint32_t value = alpha << 24;
  for (int i = 0; i < 3; i++) {
    value |= (e->premultiplied ? (sums[i] + 32640) / 65280
              : sums[3]        ? (sums[i] + sums[3] / 2) / sums[3]
                               : 0)
             << (8 * i);
  }
  return value;
}

/* The inset shadows on one pixel of the row, the first of them on top. */
static uint32_t inset_color(const InsetShadows *s, int column) {
  uint32_t color = 0;
  for (int i = s->count - 1; i >= 0; i--) {
    const InsetHole *hole = &s->holes[i];
    float covered = 1 - inset_hole(hole, column, s->x + column + .5f, s->y);
    uint32_t alpha = (uint32_t)lroundf((hole->color >> 24) * covered);
    if (alpha) {
      color = over(alpha << 24 | (hole->color & 0xffffffu), color);
    }
  }
  return color;
}

/* Every pixel of a straight edge looks like the one before it, unless it has gaps. */
static int even_edge(const CssBorderPaint *b, int side) {
  return b->style[side] != CSS_BORDER_DASHED && b->style[side] != CSS_BORDER_DOTTED;
}

int css_border_raster(const AppRect *r, int x, int y, unsigned w, unsigned h,
                      uint32_t *pixels, unsigned stride, int premultiplied) {
  if (!r || !pixels || stride < w || w > 4096 || h > 4096 || r->w <= 0 || r->h <= 0) {
    return 0;
  }
  const CssBorderPaint *b = &r->css_box;
  const CssBackgroundPaint *bgpaint = &b->background;
  CssGradientPaint gradient;
  int has_gradient =
      r->background_gradient && bgpaint->size[0] > 0 && bgpaint->size[1] > 0;
  if (has_gradient && !css_gradient_prepare(r->background_gradient, bgpaint->size[0],
                                            bgpaint->size[1], &gradient)) {
    return 0;
  }
  uint32_t background =
      r->color == STYLE_TRANSPARENT
          ? 0
          : (style_background_alpha(r->color) << 24) | ((uint32_t)r->color & 0xffffffu);
  // All four samples agree inside the border and background clip. Keep
  // supersampling the edges, even when a tile also covers the interior.
  float inset[4], margin = 0;
  for (int i = 0; i < 4; i++) {
    inset[i] = fmaxf(b->width[i], bgpaint->clip[i]);
    margin = fmaxf(margin, inset[i]);
    margin = fmaxf(margin, fmaxf(b->radius[2 * i], b->radius[2 * i + 1]));
  }
  margin += inset_reach(b);
  uint32_t solid = covered_pixel(background, premultiplied);
  if (!has_gradient && x >= margin && y >= margin && (double)x + w <= r->w - margin &&
      (double)y + h <= r->h - margin) {
    for (unsigned row = 0; row < h; row++) {
      for (unsigned col = 0; col < w; col++) {
        pixels[row * stride + col] = solid;
      }
    }
    return 1;
  }
  // Snapping a box to device pixels can leave the background a fraction of
  // a pixel narrower or wider. Test the actual sample centers in this tile.
  // Repeat and round cover the entire row, even across a tile boundary.
  double first = x + .5 - bgpaint->origin[0] - bgpaint->offset[0];
  int repeat = bgpaint->repeat[0];
  int vertical = has_gradient && !gradient.gradient->kind && gradient.axis_x == 0 &&
                 (repeat == 0 || repeat == 2 ||
                  (first >= 0 && first + w - 1 < bgpaint->size[0] &&
                   (repeat != 3 || bgpaint->area[0] < 2 * bgpaint->size[0])));
  Edge edge = {.rect = r, .premultiplied = premultiplied};
  for (int i = 0; i < 4; i++) {
    edge.clipped[2 * i] =
        fmaxf(0, b->radius[2 * i] - bgpaint->clip[i == 0 || i == 3 ? 3 : 1]);
    edge.clipped[2 * i + 1] =
        fmaxf(0, b->radius[2 * i + 1] - bgpaint->clip[i < 2 ? 0 : 2]);
  }
  for (int i = 0; i < 4; i++) {
    edge.inner[2 * i] = fmaxf(0, b->radius[2 * i] - b->width[i == 0 || i == 3 ? 3 : 1]);
    edge.inner[2 * i + 1] = fmaxf(0, b->radius[2 * i + 1] - b->width[i < 2 ? 0 : 2]);
  }
  InsetShadows shadows;
  if (!inset_open(&shadows, b, r->w, r->h, edge.inner, x, w)) {
    return 0;
  }
  int even = even_edge(b, 0) && even_edge(b, 2);
  /* Only a rounded inner corner needs a continuous path around the box. */
  for (int i = 0; i < 8; i += 2) {
    if (edge.inner[i] > 0 && edge.inner[i + 1] > 0 &&
        !(even && even_edge(b, 1) && even_edge(b, 3))) {
      middle_line(&edge.line, r);
      break;
    }
  }
  /* A horizontal gradient has the same color at every height. Repeat and
   * round leave no gaps. Between the corners, solid side edges also repeat. */
  uint32_t *across = NULL;
  if (h > 1 && has_gradient && !gradient.gradient->kind && gradient.axis_y == 0 &&
      (bgpaint->repeat[1] == 0 || bgpaint->repeat[1] == 2)) {
    /* Keep the composited background in the last output row. Its final pass
     * consumes each color before overwriting it with the finished pixel. */
    across = pixels + (size_t)(h - 1) * stride;
    css_background_row(bgpaint, &gradient, x + .5, y + .5, w, across);
    for (unsigned col = 0; col < w; col++) {
      across[col] = over(across[col], background);
    }
  }
  int repeat_row = across && !shadows.count && even_edge(b, 1) && even_edge(b, 3);
  const uint32_t *straight = NULL;
  for (unsigned row = 0; row < h; row++) {
    double top = (double)y + row, bottom = r->h - top - 1;
    if (repeat_row && top >= margin && bottom >= margin) {
      uint32_t *line = pixels + row * stride;
      if (straight) {
        memcpy(line, straight, w * sizeof *line);
        continue;
      }
      straight = line;
    }
    unsigned begin = 0, end = 0;
    if (top >= inset[0] && bottom >= inset[2]) {
      float left = inset[3], right = inset[1];
      if (top < b->radius[1]) {
        left = fmaxf(left, b->radius[0]);
      }
      if (top < b->radius[3]) {
        right = fmaxf(right, b->radius[2]);
      }
      if (bottom < b->radius[5]) {
        right = fmaxf(right, b->radius[4]);
      }
      if (bottom < b->radius[7]) {
        left = fmaxf(left, b->radius[6]);
      }
      begin = (unsigned)fmin(w, fmax(0, ceilf(left) - (double)x));
      end = (unsigned)fmin(w, fmax(0, r->w - (double)x - ceilf(right)));
    }
    if ((has_gradient && !vertical) || shadows.count) {
      inset_row(&shadows, y + row + .5f);
      uint32_t *line = pixels + row * stride;
      if (has_gradient && !across) {
        css_background_row(bgpaint, &gradient, x + .5, y + row + .5, w, line);
      }
      uint32_t image = 0, blended = background;
      for (unsigned col = 0; col < w; col++) {
        if (across) {
          blended = across[col];
        } else if (has_gradient && (!col || line[col] != image)) {
          image = line[col];
          blended = over(image, background);
        }
        uint32_t bg = blended;
        int interior = col >= begin && col < end;
        edge.inset = inset_color(&shadows, (int)col);
        if (interior && edge.inset >> 24) {
          bg = over(edge.inset, bg);
        }
        line[col] = interior
                        ? covered_pixel(bg, premultiplied)
                        : edge_pixel(&edge, x + (int)col, y + (int)row, bg, &interior);
      }
      continue;
    }
    /* One color fills the row between its edges. Corners only recede toward the
     * middle, so everything between two interior pixels is interior. */
    uint32_t bg = background;
    if (vertical) {
      bg = gradient_pixel(bgpaint, &gradient, background, x + .5, top + .5);
    }
    uint32_t *line = pixels + row * stride;
    unsigned left = 0, right = w;
    for (int interior = 0; left < w && (begin >= end || left < begin); left++) {
      double at = (double)x + left;
      if (even && left && at - 1 >= margin && at + 1 <= r->w - margin) {
        line[left] = line[left - 1];
        continue;
      }
      uint32_t value = edge_pixel(&edge, x + (int)left, y + (int)row, bg, &interior);
      if (interior == 4) {
        break;
      }
      line[left] = value;
    }
    for (int interior = 0; right > left && (begin >= end || right > end); right--) {
      uint32_t value =
          edge_pixel(&edge, x + (int)right - 1, y + (int)row, bg, &interior);
      if (interior == 4) {
        break;
      }
      line[right - 1] = value;
    }
    uint32_t fill = covered_pixel(bg, premultiplied);
    for (unsigned col = left; col < right; col++) {
      line[col] = fill;
    }
  }
  inset_close(&shadows);
  return 1;
}
