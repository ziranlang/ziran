/* SVG geometry belongs to the optional UI host, never the ZX machine. */
#include "svg.h"
#include "../numeric_text.h"
#include "svg_path.h"
#include "../bundle_internal.h"
#include "../platform.h"
#include "tree.h"
#include "layout/internal.h"
#include "text_layout.h"
#include "css/color.h"
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
  SvgRoot,
  SvgLine,
  SvgRect,
  SvgCircle,
  SvgPolyline,
  SvgPolygon,
  SvgGroup,
  SvgLinePath,
  SvgText,
  SvgDefs,
  SvgLinear,
  SvgStop
};

/* x' = a x + c y + e and y' = b x + d y + f. */
typedef struct {
  double a, b, c, d, e, f;
} SvgMatrix;

/* Which line of the text is at its y: a dominant-baseline. */
enum {
  LINE_ALPHABETIC,
  LINE_MIDDLE,
  LINE_CENTRAL,
  LINE_HANGING,
  LINE_MATHEMATICAL,
  LINE_TOP,
  LINE_BOTTOM
};

struct SvgNode {
  int kind, viewbox, stretch, paint_flags, rx_mode, ry_mode, anchor, placed, line,
      moved, crisp;
  SvgMatrix matrix;
  int text_x, text_y, turned;
  float text_turn[6];
  float text_size, text_spacing;
  uint32_t text_fill;
  double x, y, w, h, cx, cy, r, rx, ry, x1, y1, x2, y2, box[4];
  SvgPath path;
  char *path_data, *id, *fill_ref, *stroke_ref;
  int user_space, percentages;
  double offset;
  const Node *scope;
  double path_tolerance;
  size_t capacity;
  double fill_alpha, stroke_alpha;
  SvgImage image;
  double hit_x, hit_y, hit_rx, hit_ry;
};

static void *allocate(size_t count, size_t size) {
  void *p = calloc(count ? count : 1, size);
  if (!p) {
    bundle_fatal("cannot allocate SVG geometry");
  }
  return p;
}

static double number(const char **input) {
  const char *s = *input;
  while (isspace((unsigned char)*s)) {
    s++;
  }
  char *end;
  double value = ascii_strtod(s, &end);
  if (end == s || !isfinite(value) || fabs(value) > 1000000) {
    bundle_fatal("invalid SVG coordinate");
  }
  *input = end;
  return value;
}

static double scalar(const char *s) {
  double value = number(&s);
  while (isspace((unsigned char)*s)) {
    s++;
  }
  if (*s) {
    bundle_fatal("SVG coordinates must be unitless numbers");
  }
  return value;
}

static void separator(const char **s) {
  while (isspace((unsigned char)**s)) {
    (*s)++;
  }
  if (**s == ',') {
    (*s)++;
  }
}

/* INNER first, then OUTER. */
static SvgMatrix combined(SvgMatrix outer, SvgMatrix inner) {
  return (SvgMatrix){outer.a * inner.a + outer.c * inner.b,
                     outer.b * inner.a + outer.d * inner.b,
                     outer.a * inner.c + outer.c * inner.d,
                     outer.b * inner.c + outer.d * inner.d,
                     outer.a * inner.e + outer.c * inner.f + outer.e,
                     outer.b * inner.e + outer.d * inner.f + outer.f};
}

static SvgPoint moved_point(SvgMatrix m, double x, double y, float move) {
  return (SvgPoint){(float)(m.a * x + m.c * y + m.e), (float)(m.b * x + m.d * y + m.f),
                    move};
}

/* How much longer a line gets on average. */
static double scale_of(SvgMatrix m) {
  return sqrt(fabs(m.a * m.d - m.b * m.c));
}

/* The transform attribute: a list of functions with plain numbers, angles in degrees.
 */
static SvgMatrix transform_list(const char *s) {
  static const struct {
    const char *name;
    int least, most;
  } functions[] = {{"translate", 1, 2}, {"rotate", 1, 3}, {"scale", 1, 2},
                   {"matrix", 6, 6},    {"skewX", 1, 1},  {"skewY", 1, 1}};

  SvgMatrix all = {1, 0, 0, 1, 0, 0};
  for (;;) {
    separator(&s);
    if (!*s || !strcmp(s, "none")) {
      return all;
    }
    size_t length = strcspn(s, " \t\r\n(");
    int which = -1;
    for (int i = 0; i < 6; i++) {
      if (strlen(functions[i].name) == length &&
          !strncmp(s, functions[i].name, length)) {
        which = i;
      }
    }
    s += length;
    while (isspace((unsigned char)*s)) {
      s++;
    }
    if (which < 0 || *s != '(') {
      bundle_fatal("invalid SVG transform");
    }
    s++;
    double v[6] = {0};
    int count = 0;
    while (*s != ')') {
      if (count == functions[which].most) {
        bundle_fatal("invalid SVG transform");
      }
      v[count++] = number(&s);
      separator(&s);
    }
    s++;
    if (count < functions[which].least || (which == 1 && count == 2)) {
      bundle_fatal("invalid SVG transform");
    }
    const double angle = v[0] * M_PI / 180;
    SvgMatrix one = {1, 0, 0, 1, 0, 0};
    if (which == 0) {
      one.e = v[0];
      one.f = v[1];
    } else if (which == 1) {
      one = (SvgMatrix){cos(angle), sin(angle), -sin(angle), cos(angle), 0, 0};
      one.e = v[1] - one.a * v[1] - one.c * v[2];
      one.f = v[2] - one.b * v[1] - one.d * v[2];
    } else if (which == 2) {
      one.a = v[0];
      one.d = count == 2 ? v[1] : v[0];
    } else if (which == 3) {
      one = (SvgMatrix){v[0], v[1], v[2], v[3], v[4], v[5]};
    } else if (which == 4) {
      one.c = tan(angle);
    } else {
      one.b = tan(angle);
    }
    all = combined(all, one);
  }
}

static int text_line(const char *value) {
  static const struct {
    const char *name;
    int line;
  } lines[] = {{"auto", LINE_ALPHABETIC},        {"alphabetic", LINE_ALPHABETIC},
               {"middle", LINE_MIDDLE},          {"central", LINE_CENTRAL},
               {"hanging", LINE_HANGING},        {"mathematical", LINE_MATHEMATICAL},
               {"text-before-edge", LINE_TOP},   {"text-top", LINE_TOP},
               {"text-after-edge", LINE_BOTTOM}, {"text-bottom", LINE_BOTTOM},
               {"ideographic", LINE_BOTTOM}};

  for (size_t i = 0; i < sizeof lines / sizeof *lines; i++) {
    if (!strcmp(value, lines[i].name)) {
      return lines[i].line;
    }
  }
  return LINE_ALPHABETIC;
}

/* How far that line is above the one the letters stand on, as Chromium places it. */
static double line_above(int line, PlatformFontMetrics m, double size) {
  switch (line) {
  case LINE_MIDDLE:
    return size / 4; /* Half of a usual x height. */
  case LINE_CENTRAL:
    return (m.ascent - m.descent) / 2.0;
  case LINE_HANGING:
    return m.ascent * 0.8;
  case LINE_MATHEMATICAL:
    return m.ascent / 2.0;
  case LINE_TOP:
    return m.ascent;
  case LINE_BOTTOM:
    return -m.descent;
  default:
    return 0;
  }
}

static uint32_t color(const char *s) {
  if (!strcmp(s, "none")) {
    return 0;
  }
  if (!strcmp(s, "currentColor")) {
    return 1; /* Resolved from inherited HTML color. */
  }
  /* Everything CSS reads, which the theme of the original writes: rgba() and
   * transparent, beside the #hex the bundle keeps to. The parser refuses
   * malformed, missing or endless numbers itself. */
  unsigned rgb, opacity;
  if (!css_color(s, NULL, NULL, &rgb, &opacity)) {
    bundle_fatal("SVG paint requires #rgb, #rrggbb, none, currentColor, rgba() or "
                 "transparent");
  }
  return ((opacity & 255u) << 24) | (rgb & 0xffffffu);
}

SvgNode *svg_create(const char *tag) {
  static const char *const tags[] = {
      "svg", "line", "rect", "circle", "polyline",       "polygon",
      "g",   "path", "text", "defs",   "linearGradient", "stop"};
  for (int i = 0; i <= SvgStop; i++) {
    if (!strcmp(tag, tags[i])) {
      SvgNode *s = allocate(1, sizeof *s);
      s->kind = i;
      if (i == SvgLinear) {
        s->x2 = 1;
        s->percentages = 4;
      } else if (i == SvgStop) {
        s->path.fill = 0xff000000u;
      }
      s->path.stroke_width = 1;
      s->fill_alpha = s->stroke_alpha = 1;
      return s;
    }
  }
  return NULL;
}

static void point(SvgNode *s, double x, double y, int move) {
  if (!isfinite(x) || !isfinite(y) || fabs(x) > 1000000 || fabs(y) > 1000000) {
    bundle_fatal("invalid SVG coordinate");
  }
  if (s->path.count == s->capacity) {
    size_t capacity = s->capacity ? s->capacity * 2 : 16;
    SvgPoint *points = realloc(s->path.points, capacity * sizeof *points);
    if (!points) {
      bundle_fatal("cannot allocate SVG points");
    }
    s->path.points = points;
    s->capacity = capacity;
  }
  s->path.points[s->path.count++] = (SvgPoint){(float)x, (float)y, (float)move};
}

static double gradient_number(const char *value, int *percentages, int bit) {
  double v = number(&value);
  *percentages &= ~bit;
  if (!strcmp(value, "%")) {
    *percentages |= bit;
    return v / 100;
  }
  if (*value && (!bit || strcmp(value, "px"))) {
    bundle_fatal("invalid SVG gradient unit");
  }
  return v;
}

void svg_attribute(SvgNode *s, const char *name, const char *value) {
  double *target = NULL;
  if (s->kind == SvgLinear) {
    if (!strcmp(name, "id")) {
      free(s->id);
      s->id = strdup(value);
      if (!s->id) {
        bundle_fatal("cannot allocate SVG gradient id");
      }
    } else if (!strcmp(name, "gradientUnits")) {
      s->user_space = !strcmp(value, "userSpaceOnUse");
    } else if (!strcmp(name, "x1")) {
      s->x1 = gradient_number(value, &s->percentages, 1);
    } else if (!strcmp(name, "y1")) {
      s->y1 = gradient_number(value, &s->percentages, 2);
    } else if (!strcmp(name, "x2")) {
      s->x2 = gradient_number(value, &s->percentages, 4);
    } else if (!strcmp(name, "y2")) {
      s->y2 = gradient_number(value, &s->percentages, 8);
    }
    return;
  }
  if (s->kind == SvgStop) {
    if (!strcmp(name, "offset")) {
      s->offset = fmin(1, fmax(0, gradient_number(value, &s->percentages, 0)));
    } else if (!strcmp(name, "stop-color") || !strcmp(name, "stopColor")) {
      s->path.fill = color(value);
    } else if (!strcmp(name, "stop-opacity") || !strcmp(name, "stopOpacity")) {
      s->fill_alpha = fmin(1, fmax(0, gradient_number(value, &s->percentages, 0)));
    }
    return;
  }

  static const struct {
    const char *name;
    size_t offset;
  } attributes[] = {{"x", offsetof(SvgNode, x)},     {"y", offsetof(SvgNode, y)},
                    {"w", offsetof(SvgNode, w)},     {"h", offsetof(SvgNode, h)},
                    {"cx", offsetof(SvgNode, cx)},   {"cy", offsetof(SvgNode, cy)},
                    {"r", offsetof(SvgNode, r)},     {"x1", offsetof(SvgNode, x1)},
                    {"y1", offsetof(SvgNode, y1)},   {"x2", offsetof(SvgNode, x2)},
                    {"y2", offsetof(SvgNode, y2)},   {"width", offsetof(SvgNode, w)},
                    {"height", offsetof(SvgNode, h)}};

  for (size_t i = 0; i < sizeof attributes / sizeof attributes[0]; i++) {
    if (name[0] == attributes[i].name[0] && !strcmp(name, attributes[i].name)) {
      target = (double *)((char *)s + attributes[i].offset);
      break;
    }
  }
  if (target) {
    *target = scalar(value);
    if ((target == &s->w || target == &s->h || target == &s->r) && *target < 0) {
      bundle_fatal("negative SVG size");
    }
    return;
  }
  if (!strcmp(name, "text-anchor") || !strcmp(name, "textAnchor")) {
    s->anchor = !strcmp(value, "middle") ? 1 : !strcmp(value, "end") ? 2 : 0;
    return;
  }
  if (!strcmp(name, "dominant-baseline") || !strcmp(name, "dominantBaseline")) {
    s->line = text_line(value);
    return;
  }
  if (!strcmp(name, "shape-rendering") || !strcmp(name, "shapeRendering")) {
    s->crisp = !strcmp(value, "crispEdges");
    return;
  }
  if (!strcmp(name, "transform")) {
    if (s->kind == SvgRoot) {
      bundle_fatal("SVG transforms belong to the elements in svg");
    }
    s->matrix = transform_list(value);
    s->moved = 1;
    return;
  }
  if (!strcmp(name, "viewBox")) {
    const char *p = value;
    for (int i = 0; i < 4; i++) {
      if (i) {
        separator(&p);
      }
      s->box[i] = number(&p);
    }
    while (isspace((unsigned char)*p)) {
      p++;
    }
    if (*p || s->box[2] <= 0 || s->box[3] <= 0) {
      bundle_fatal("invalid SVG viewBox");
    }
    s->viewbox = 1;
  } else if (!strcmp(name, "preserveAspectRatio")) {
    /* A mark that the charts draw stretches over its box instead of keeping
     * the sides of its box together. */
    if (strcmp(value, "xMidYMid meet") && strcmp(value, "none")) {
      bundle_fatal("unsupported SVG aspect ratio");
    }
    s->stretch = !strcmp(value, "none");

  } else if (!strcmp(name, "points")) {
    s->path.count = 0;
    const char *p = value;
    while (isspace((unsigned char)*p)) {
      p++;
    }
    while (*p) {
      double x = number(&p);
      separator(&p);
      double y = number(&p);
      point(s, x, y, 0);
      separator(&p);
    }
  } else if (!strcmp(name, "d")) {
    if (s->kind != SvgLinePath) {
      bundle_fatal("SVG path data requires a path element");
    }
    free(s->path_data);
    s->path_data = strdup(value);
    if (!s->path_data) {
      bundle_fatal("cannot allocate SVG path data");
    }
    s->path_tolerance = 0.2;
    svg_path_parse(&s->path, value, s->path_tolerance);
    s->capacity = s->path.count;
  } else if (!strcmp(name, "fill") || !strcmp(name, "stroke")) {
    int stroke = !strcmp(name, "stroke");
    s->paint_flags |= stroke ? 2 : 1;
    char **ref = stroke ? &s->stroke_ref : &s->fill_ref;
    free(*ref);
    *ref = NULL;
    size_t n = strlen(value);
    if (n > 6 && !strncmp(value, "url(#", 5) && value[n - 1] == ')') {
      *ref = allocate(n - 5, 1);
      memcpy(*ref, value + 5, n - 6);
      if (stroke) {
        s->path.stroke = 0;
      } else {
        s->path.fill = 0;
      }
    } else if (stroke) {
      s->path.stroke = color(value);
    } else {
      s->path.fill = color(value);
    }
  } else if (!strcmp(name, "fill-opacity") || !strcmp(name, "stroke-opacity")) {
    double alpha = scalar(value);
    if (alpha < 0 || alpha > 1) {
      bundle_fatal("SVG opacity must be between zero and one");
    }
    if (!strcmp(name, "fill-opacity")) {
      s->fill_alpha = alpha;
      s->paint_flags |= 4;
    } else {
      s->stroke_alpha = alpha;
      s->paint_flags |= 8;
    }
  } else if (!strcmp(name, "stroke-width")) {
    double width = scalar(value);
    if (width < 0) {
      bundle_fatal("negative SVG stroke width");
    }
    s->path.stroke_width = (float)width;
    s->paint_flags |= 16;
  } else if (!strcmp(name, "stroke-linecap") || !strcmp(name, "stroke-linejoin")) {
    int cap = !strcmp(name, "stroke-linecap"),
        v = !strcmp(value, cap ? "butt" : "miter")     ? 0
            : !strcmp(value, "round")                  ? 1
            : !strcmp(value, cap ? "square" : "bevel") ? 2
                                                       : -1;
    if (v < 0) {
      bundle_fatal("invalid SVG stroke style");
    }
    if (cap) {
      s->path.cap = v;
      s->paint_flags |= 32;
    } else {
      s->path.join = v;
      s->paint_flags |= 64;
    }
  } else if (!strcmp(name, "rx") || !strcmp(name, "ry")) {
    if (s->kind != SvgRect) {
      bundle_fatal("SVG corner radii require rect");
    }
    int mode = 0;
    double radius = 0;
    if (strcmp(value, "auto")) {
      const char *p = value;
      radius = number(&p);
      mode = 1;
      if (*p == '%') {
        mode = 2;
        p++;
      } else if (!strncmp(p, "px", 2)) {
        p += 2;
      }
      while (isspace((unsigned char)*p)) {
        p++;
      }
      if (*p) {
        bundle_fatal("unsupported SVG corner radius unit");
      }
      if (radius < 0) {
        return; /* Invalid declarations leave the initial auto. */
      }
    }
    if (!strcmp(name, "rx")) {
      s->rx = radius;
      s->rx_mode = mode;
    } else {
      s->ry = radius;
      s->ry_mode = mode;
    }
  } else if (!strcmp(name, "opacity")) {
    bundle_fatal("unsupported SVG attribute %s", name);
  }
}

static void clear_image(SvgImage *image) {
  for (size_t i = 0; i < image->count; i++) {
    free(image->paths[i].points);
    free(image->paths[i].fill_gradient);
    free(image->paths[i].stroke_gradient);
  }
  free(image->paths);
  *image = (SvgImage){0};
}

void svg_dispose(SvgNode *s) {
  if (s) {
    free(s->id);
    free(s->fill_ref);
    free(s->stroke_ref);
    free(s->path.points);
    free(s->path_data);
    clear_image(&s->image);
    free(s);
  }
}

static uint32_t paint(uint32_t color, double alpha, unsigned long inherited) {
  if (color == 1) {
    color = style_argb(inherited);
  }
  return (color & 0xffffffu) | ((uint32_t)lround((color >> 24) * alpha) << 24);
}

static uint32_t css_fill(const Style *style) {
  unsigned kind = style->fill_set & 3;
  if (kind == 2) {
    return 1;
  }
  if (style->fill == STYLE_TRANSPARENT) {
    return 0;
  }
  return style_argb(style->fill);
}

static uint32_t resolved_fill(const Style *style, const SvgNode *shape,
                              const SvgNode *parent) {
  if (style->fill_set & 4) {
    return css_fill(style);
  }
  if (shape->paint_flags & 1) {
    return shape->path.fill;
  }
  return parent->path.fill;
}

static void rectangle(SvgNode *s, double sx, double sy) {
  double rx = s->rx_mode == 2 ? s->rx * s->w / 100 : s->rx_mode ? s->rx : 0;
  double ry = s->ry_mode == 2 ? s->ry * s->h / 100 : s->ry_mode ? s->ry : 0;
  if (!s->rx_mode) {
    rx = ry;
  }
  if (!s->ry_mode) {
    ry = rx;
  }
  rx = fmin(rx, s->w / 2);
  ry = fmin(ry, s->h / 2);
  s->path.count = 0;
  if (rx <= 0 || ry <= 0) {
    return;
  }
  /* Bound the flattened arc error in destination pixels, as for paths. */
  double radius = fmax(rx * sx, ry * sy);
  int segments = (int)ceil((M_PI / 2) / (2 * acos(1 - fmin(0.2 / radius, 1))));
  if (segments < 1) {
    segments = 1;
  }
  for (int corner = 0; corner < 4; corner++) {
    double cx = s->x + (corner < 2 ? s->w - rx : rx);
    double cy = s->y + (corner == 0 || corner == 3 ? ry : s->h - ry);
    for (int i = 0; i <= segments; i++) {
      double angle = (corner - 1) * M_PI / 2 + i * (M_PI / 2) / segments;
      point(s, cx + rx * cos(angle), cy + ry * sin(angle), 0);
    }
  }
}

/* Letters keep their own space: one that is only larger is drawn in place, any other
   goes through a turned group. */
static void text_layout_place(Bundle *b, Node *node, SvgNode *shape, int x, int y,
                              SvgMatrix m) {
  const Style *style = &b->style[node->style_id];
  const double scale = scale_of(m);
  const float spacing =
      (style->flags & STYLE_LETTER_SPACING) ? style->letter_spacing : 0;
  TextFont font = {style->font, (float)((style->size ? style->size : 16) * scale),
                   style->weight, style->italic, (float)(spacing * scale)};
  if (!(font.size > 0)) {
    return;
  }
  const int width = text_font_width(font, node->text);
  const PlatformFontMetrics metrics =
      platform_font_metrics(font.font, font.size, font.weight, font.italic);
  const double left = shape->anchor == 1 ? width / 2.0 : shape->anchor == 2 ? width : 0;
  const double above = metrics.baseline - line_above(shape->line, metrics, font.size);
  const int height = metrics.ascent + metrics.descent;
  shape->turned = m.b != 0 || m.c != 0 || m.a <= 0 || fabs(m.a - m.d) > 1e-9;
  if (shape->turned) {
    shape->text_x = (int)lround(shape->x * scale - left);
    shape->text_y = (int)lround(shape->y * scale - above);
    const float turn[6] = {(float)(m.a / scale), (float)(m.b / scale),
                           (float)(m.c / scale), (float)(m.d / scale),
                           (float)(m.e + x),     (float)(m.f + y)};
    memcpy(shape->text_turn, turn, sizeof turn);
    const AppClip box = app_transform_extent(
        turn, (AppClip){shape->text_x, shape->text_y, width, height}, 0);
    node->x = box.x;
    node->y = box.y;
    node->w = box.w;
    node->h = box.h;
  } else {
    const SvgPoint at = moved_point(m, shape->x, shape->y, 0);
    node->x = shape->text_x = (int)lround(x + at.x - left);
    node->y = shape->text_y = (int)lround(y + at.y - above);
    node->w = width;
    node->h = height;
  }
  shape->text_size = font.size;
  shape->text_spacing = font.spacing;
  shape->placed = 1;
}

/* Where a line of that width goes so that both its edges are between pixels. */
static float whole_line(float at, float width) {
  const float whole = fmaxf(1, roundf(width));
  return floorf(at - whole / 2 + 0.5f) + whole / 2;
}

static const Node *gradient_node(const Bundle *b, const Node *scope, const char *id) {
  for (int i = 0; i < scope->nkids; i++) {
    const Node *child = &b->node[scope->kids[i]];
    const SvgNode *s = child->svg;
    if (!s) {
      continue;
    }
    if (s->kind == SvgLinear && s->id && !strcmp(s->id, id)) {
      return child;
    }
    if (s->kind == SvgDefs || s->kind == SvgGroup) {
      const Node *found = gradient_node(b, child, id);
      if (found) {
        return found;
      }
    }
  }
  return NULL;
}

static SvgGradient *gradient(const Bundle *b, const Node *scope, const char *id,
                             const SvgNode *shape, const SvgPath *path, SvgMatrix m,
                             int width, int height, double alpha,
                             unsigned long inherited, uint32_t *solid) {
  const Node *node = gradient_node(b, scope, id);
  if (!node || !node->nkids) {
    return NULL;
  }
  const SvgNode *g = node->svg;
  double x1 = g->x1, y1 = g->y1, x2 = g->x2, y2 = g->y2;
  if (g->user_space) {
    double w = scope->svg->viewbox ? scope->svg->box[2] : width;
    double h = scope->svg->viewbox ? scope->svg->box[3] : height;
    if (g->percentages & 1) {
      x1 *= w;
    }
    if (g->percentages & 2) {
      y1 *= h;
    }
    if (g->percentages & 4) {
      x2 *= w;
    }
    if (g->percentages & 8) {
      y2 *= h;
    }
  } else {
    double l = path->points[0].x, r = l, t = path->points[0].y, d = t;
    if (shape->kind == SvgCircle) {
      l = shape->cx - shape->r;
      r = shape->cx + shape->r;
      t = shape->cy - shape->r;
      d = shape->cy + shape->r;
    } else {
      for (size_t i = 1; i < path->count; i++) {
        l = fmin(l, path->points[i].x);
        r = fmax(r, path->points[i].x);
        t = fmin(t, path->points[i].y);
        d = fmax(d, path->points[i].y);
      }
    }
    if (l == r || t == d) {
      return NULL;
    }
    m = combined(m, (SvgMatrix){r - l, 0, 0, d - t, l, t});
  }
  SvgGradient *out = allocate(1, sizeof *out + node->nkids * sizeof *out->stops);
  double offset = 0;
  for (int i = 0; i < node->nkids; i++) {
    const SvgNode *stop = b->node[node->kids[i]].svg;
    if (!stop || stop->kind != SvgStop) {
      continue;
    }
    offset = fmax(offset, stop->offset);
    out->stops[out->count++] = (SvgColorStop){
        offset, paint(stop->path.fill, alpha * stop->fill_alpha, inherited)};
  }
  /* Transform the normal to the color bands by the inverse transpose. Simply
     moving both endpoints skews the ramp under nonuniform scaling. */
  double dx = x2 - x1, dy = y2 - y1, det = m.a * m.d - m.b * m.c;
  double nx = m.d * dx - m.b * dy, ny = m.a * dy - m.c * dx;
  double norm = nx * nx + ny * ny;
  if (out->count < 2 || !norm || !det) {
    if (out->count) {
      *solid = out->stops[out->count - 1].color;
    }
    free(out);
    return NULL;
  }
  double k = det * (dx * dx + dy * dy) / norm;
  out->x1 = m.a * x1 + m.c * y1 + m.e;
  out->y1 = m.b * x1 + m.d * y1 + m.f;
  out->x2 = out->x1 + nx * k;
  out->y2 = out->y1 + ny * k;
  return out;
}

static void shape_layout(Bundle *b, int id, SvgImage *image, const SvgNode *parent,
                         int x, int y, int width, int height, SvgMatrix m,
                         unsigned long inherited) {
  Node *node = &b->node[id];
  if (node->tag == UI_TAG_title) {
    return;
  }
  SvgNode *shape = node->svg;
  if (!shape || shape->kind == SvgRoot || (*node->text && shape->kind != SvgText)) {
    bundle_fatal("unsupported SVG child");
  }
  if (shape->kind >= SvgDefs) {
    return;
  }
  if (shape->moved) {
    m = combined(m, shape->matrix);
  }
  if (shape->kind == SvgText) {
    const Style *style = &b->style[node->style_id];
    if ((style->flags & STYLE_DISPLAY) && style->display == STYLE_DISPLAY_NONE) {
      return;
    }
    unsigned long text_color = (style->flags & STYLE_COLOR) ? style->color : inherited;
    shape->text_fill = paint(
        resolved_fill(style, shape, parent),
        shape->paint_flags & 4 ? shape->fill_alpha : parent->fill_alpha, text_color);
    text_layout_place(b, node, shape, x, y, m);
    return;
  }
  Style *style = &b->style[node->style_id];
  if ((style->flags & STYLE_DISPLAY) && style->display == STYLE_DISPLAY_NONE) {
    return;
  }
  char *fill_ref = (style->fill_set & 4)      ? NULL
                   : (shape->paint_flags & 1) ? shape->fill_ref
                                              : parent->fill_ref;
  char *stroke_ref = (shape->paint_flags & 2) ? shape->stroke_ref : parent->stroke_ref;
  if (shape->kind == SvgGroup) {
    SvgNode merged = *shape;
    merged.scope = parent->scope;
    merged.fill_ref = fill_ref;
    merged.stroke_ref = stroke_ref;
    merged.path.fill = resolved_fill(style, shape, parent);
    if (!(shape->paint_flags & 2)) {
      merged.path.stroke = parent->path.stroke;
    }
    if (!(shape->paint_flags & 4)) {
      merged.fill_alpha = parent->fill_alpha;
    }
    if (!(shape->paint_flags & 8)) {
      merged.stroke_alpha = parent->stroke_alpha;
    }
    if (!(shape->paint_flags & 16)) {
      merged.path.stroke_width = parent->path.stroke_width;
    }
    if (!(shape->paint_flags & 32)) {
      merged.path.cap = parent->path.cap;
    }
    if (!(shape->paint_flags & 64)) {
      merged.path.join = parent->path.join;
    }
    node->x = x;
    node->y = y;
    node->w = width;
    node->h = height;
    for (int i = 0; i < node->nkids; i++) {
      shape_layout(b, node->kids[i], image, &merged, x, y, width, height, m, inherited);
    }
    return;
  }
  if (node->nkids) {
    bundle_fatal("SVG shape cannot have children");
  }
  const double scale = scale_of(m);
  if (scale <= 0) {
    return;
  }
  if (shape->path_data) {
    double tolerance = 0.2 / fmax(hypot(m.a, m.b), hypot(m.c, m.d));
    if (tolerance != shape->path_tolerance) {
      svg_path_parse(&shape->path, shape->path_data, tolerance);
      shape->path_tolerance = tolerance;
      shape->capacity = shape->path.count;
    }
  }
  if (shape->kind == SvgRect) {
    if (shape->w <= 0 || shape->h <= 0) {
      return;
    }
    rectangle(shape, hypot(m.a, m.b), hypot(m.c, m.d));
  }
  SvgPath path = shape->path;
  unsigned long shape_color = (style->flags & STYLE_COLOR) ? style->color : inherited;
  path.fill = paint(resolved_fill(style, shape, parent),
                    shape->paint_flags & 4 ? shape->fill_alpha : parent->fill_alpha,
                    shape_color);
  path.stroke = paint(
      shape->paint_flags & 2 ? path.stroke : parent->path.stroke,
      shape->paint_flags & 8 ? shape->stroke_alpha : parent->stroke_alpha, shape_color);
  path.stroke_width =
      (shape->paint_flags & 16 ? path.stroke_width : parent->path.stroke_width) *
      (float)scale;
  path.cap = shape->paint_flags & 32 ? path.cap : parent->path.cap;
  path.join = shape->paint_flags & 64 ? path.join : parent->path.join;
  SvgPoint local[4];
  if (shape->kind == SvgLine) {
    local[0] = (SvgPoint){shape->x1, shape->y1, 0};
    local[1] = (SvgPoint){shape->x2, shape->y2, 0};
    path.points = local;
    path.count = 2;
    path.fill = 0;
  } else if (shape->kind == SvgRect) {
    if (!path.count) {
      local[0] = (SvgPoint){shape->x, shape->y, 0};
      local[1] = (SvgPoint){shape->x + shape->w, shape->y, 0};
      local[2] = (SvgPoint){shape->x + shape->w, shape->y + shape->h, 0};
      local[3] = (SvgPoint){shape->x, shape->y + shape->h, 0};
      path.points = local;
      path.count = 4;
    }
    path.closed = 1;
  } else if (shape->kind == SvgCircle) {
    if (shape->r <= 0) {
      return;
    }
    path.points = local;
    path.closed = 1;
    if ((m.b == 0 && m.c == 0) || (fabs(m.a - m.d) < 1e-9 && fabs(m.b + m.c) < 1e-9)) {
      local[0] = (SvgPoint){shape->cx, shape->cy, 0};
      local[1] = (SvgPoint){shape->r * hypot(m.a, m.b), shape->r * hypot(m.c, m.d), 0};
      path.count = 2;
      path.ellipse = 1;
    } else {
      shape->path.count = 0; /* A slanted circle is drawn from its outline. */
      for (int i = 0; i < 96; i++) {
        const double angle = i * M_PI / 48;
        point(shape, shape->cx + shape->r * cos(angle),
              shape->cy + shape->r * sin(angle), 0);
      }
      path.points = shape->path.points;
      path.count = shape->path.count;
    }
  } else {
    path.closed = shape->kind == SvgPolygon;
  }
  if (!path.count) {
    return;
  }
  if (fill_ref && shape->kind != SvgLine) {
    path.fill_gradient =
        gradient(b, parent->scope, fill_ref, shape, &path, m, width, height,
                 shape->paint_flags & 4 ? shape->fill_alpha : parent->fill_alpha,
                 shape_color, &path.fill);
  }
  if (stroke_ref) {
    path.stroke_gradient =
        gradient(b, parent->scope, stroke_ref, shape, &path, m, width, height,
                 shape->paint_flags & 8 ? shape->stroke_alpha : parent->stroke_alpha,
                 shape_color, &path.stroke);
  }
  SvgPoint *points = allocate(path.count, sizeof *points);
  const int crisp = shape->crisp && shape->kind == SvgLine && path.stroke_width > 0;
  double left = width, top = height, right = 0, bottom = 0;
  for (size_t p = 0; p < path.count; p++) {
    points[p] =
        path.ellipse && p == 1
            ? path.points[p]
            : moved_point(m, path.points[p].x, path.points[p].y, path.points[p].move);
    if (crisp && p) {
      /* An upright or level line fills whole pixels. */
      if (points[0].x == points[1].x) {
        points[0].x = points[1].x = whole_line(points[0].x, path.stroke_width);
      } else if (points[0].y == points[1].y) {
        points[0].y = points[1].y = whole_line(points[0].y, path.stroke_width);
      }
    }
    if (path.ellipse) {
      continue;
    }
    left = fmin(left, points[p].x);
    top = fmin(top, points[p].y);
    right = fmax(right, points[p].x);
    bottom = fmax(bottom, points[p].y);
  }
  if (path.ellipse) {
    left = points[0].x - points[1].x;
    right = points[0].x + points[1].x;
    top = points[0].y - points[1].y;
    bottom = points[0].y + points[1].y;
  }
  path.points = points;
  image->paths[image->count++] = path;
  double inset = path.stroke_width / 2;
  node->x = x + (int)floor(fmax(0, left - inset));
  node->y = y + (int)floor(fmax(0, top - inset));
  node->w = (int)ceil(fmin(width, right + inset)) - (node->x - x);
  node->h = (int)ceil(fmin(height, bottom + inset)) - (node->y - y);
  if (node->w < 0) {
    node->w = 0;
  }
  if (node->h < 0) {
    node->h = 0;
  }
  if (path.ellipse) {
    shape->hit_x = x + points[0].x - node->x;
    shape->hit_y = y + points[0].y - node->y;
    shape->hit_rx = points[1].x + inset;
    shape->hit_ry = points[1].y + inset;
  }
  if ((node->event != 0xffff || node->pointer_event[0] != 0xffff ||
       node->context_event != 0xffff) &&
      node->w && node->h) {
    if (b->scene.nbutton >= MAX_BUTTON) {
      bundle_fatal("too many SVG controls");
    }
    app_room(&b->scene, APP_ROOM_BUTTON, b->scene.nbutton + 1);
    b->scene.button[b->scene.nbutton++] = (AppButton){.x = node->x,
                                                      .y = node->y,
                                                      .w = node->w,
                                                      .h = node->h,
                                                      .event = node->event,
                                                      .arg = node->arg,
                                                      .owner = b,
                                                      .kind = 5};
  }
}

// One slot per leaf shape, including shapes in nested SVG groups. A small
// icon should not reserve a path for every unrelated node on the screen.
static size_t shape_count(const Bundle *b, const Node *parent) {
  size_t count = 0;
  for (int i = 0; i < parent->nkids; i++) {
    const Node *child = &b->node[parent->kids[i]];
    count += child->svg && child->svg->kind == SvgGroup ? shape_count(b, child) : 1;
  }
  return count;
}

static void paint_texts(Bundle *b, const Node *parent) {
  for (int i = 0; i < parent->nkids; i++) {
    Node *node = &b->node[parent->kids[i]];
    SvgNode *shape = node->svg;
    if (!shape) {
      continue;
    }
    if (shape->kind == SvgGroup) {
      paint_texts(b, node);
    } else if (shape->kind == SvgText && shape->placed) {
      const Style *style = &b->style[node->style_id];
      if (shape->turned) {
        layout_paint(b, PaintTransformBegin, parent->kids[i] + 1);
        memcpy(b->scene.paint[b->scene.npaint - 1].transform, shape->text_turn,
               sizeof shape->text_turn);
      }
      layout_label(
          b, style, node->text ? node->text : "",
          (TextFont){style->font, shape->text_size, style->weight, style->italic,
                     shape->text_spacing},
          (AppClip){.x = shape->text_x}, 0, shape->text_y,
          style_background_color(shape->text_fill & 0xffffffu, shape->text_fill >> 24));
      if (shape->turned) {
        layout_paint(b, PaintTransformEnd, 1);
      }
      shape->placed = 0;
    }
  }
}

void svg_layout(Bundle *b, int index, int x, int y, int width, int height,
                unsigned long inherited) {
  Node *root = &b->node[index];
  SvgNode *s = root->svg;
  if (!s || s->kind != SvgRoot) {
    bundle_fatal("SVG shapes must be direct children of svg");
  }
  clear_image(&s->image);
  if (width <= 0 || height <= 0) {
    return;
  }
  SvgMatrix m = {1, 0, 0, 1, 0, 0};
  if (s->viewbox) {
    /* A box that stretches fills the whole element, one side at a time. */
    m.a = s->stretch ? width / s->box[2] : fmin(width / s->box[2], height / s->box[3]);
    m.d = s->stretch ? height / s->box[3] : m.a;
    m.e = (width - s->box[2] * m.a) / 2 - s->box[0] * m.a;
    m.f = (height - s->box[3] * m.d) / 2 - s->box[1] * m.d;
  }
  s->image.paths = allocate(shape_count(b, root), sizeof *s->image.paths);
  const Style *root_style = &b->style[root->style_id];
  SvgNode parent = *s;
  parent.scope = root;
  if ((root_style->fill_set & 4) ||
      ((root_style->fill_set & 3) && !(s->paint_flags & 1))) {
    parent.fill_ref = NULL;
    parent.path.fill = css_fill(root_style);
  } else if (!(s->paint_flags & 1)) {
    parent.path.fill = 0xff000000u;
  }
  for (int i = 0; i < root->nkids; i++) {
    shape_layout(b, root->kids[i], &s->image, &parent, x, y, width, height, m,
                 inherited);
  }
  if (b->scene.nimage >= MAX_IMAGE || b->scene.npaint >= MAX_PAINT) {
    bundle_fatal("too many SVG images");
  }
  app_room(&b->scene, APP_ROOM_IMAGE, b->scene.nimage + 1);
  app_room(&b->scene, APP_ROOM_PAINT, b->scene.npaint + 1);
  int at = b->scene.nimage++;
  b->scene.image[at] =
      (AppImage){.svg = &s->image, .x = x, .y = y, .w = width, .h = height};
  b->scene.paint[b->scene.npaint++] = (AppPaint){.kind = PaintImage, .index = at};
  paint_texts(b, root);
}

int svg_hit(const Bundle *b, int index, int x, int y) {
  const Node *n = &b->node[index];
  const SvgNode *s = n->svg;
  if (!s || s->kind != SvgCircle) {
    return 1;
  }
  double dx = (x - n->x - s->hit_x) / s->hit_rx, dy = (y - n->y - s->hit_y) / s->hit_ry;
  return dx * dx + dy * dy <= 1;
}
