/* SVG geometry belongs to the optional UI host, never the ZX machine. */
#include "svg.h"
#include "../numeric_text.h"
#include "svg_path.h"
#include "../bundle_internal.h"
#include "tree.h"
#include "layout/internal.h"
#include "text_layout.h"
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
  SvgText
};

struct SvgNode {
  int kind, viewbox, paint_flags, rx_mode, ry_mode, anchor, text_size, placed;
  uint32_t text_fill;
  double x, y, w, h, cx, cy, r, rx, ry, x1, y1, x2, y2, box[4];
  SvgPath path;
  char *path_data;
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

static uint32_t color(const char *s) {
  if (!strcmp(s, "none")) {
    return 0;
  }
  if (!strcmp(s, "currentColor")) {
    return 1; /* Resolved from inherited HTML color. */
  }
  size_t n = strlen(s);
  if (*s != '#' || (n != 4 && n != 7)) {
    bundle_fatal("SVG paint requires #rgb, #rrggbb, none or currentColor");
  }
  uint32_t rgb = 0;
  for (size_t i = 1; i < n; i++) {
    int c = tolower((unsigned char)s[i]), digit = c >= '0' && c <= '9'   ? c - '0'
                                                  : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                                                         : -1;
    if (digit < 0) {
      bundle_fatal("invalid SVG paint");
    }
    rgb = n == 4 ? (rgb << 8) | (unsigned)(digit * 17) : (rgb << 4) | (unsigned)digit;
  }
  return 0xff000000u | rgb;
}

SvgNode *svg_create(const char *tag) {
  static const char *const tags[] = {"svg",     "line", "rect", "circle", "polyline",
                                     "polygon", "g",    "path", "text"};
  for (int i = 0; i < 9; i++) {
    if (!strcmp(tag, tags[i])) {
      SvgNode *s = allocate(1, sizeof *s);
      s->kind = i;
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

void svg_attribute(SvgNode *s, const char *name, const char *value) {
  double *target = NULL;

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
  if (!strcmp(name, "text-anchor")) {
    s->anchor = !strcmp(value, "middle") ? 1 : !strcmp(value, "end") ? 2 : 0;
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
    if (strcmp(value, "xMidYMid meet")) {
      bundle_fatal("unsupported SVG aspect ratio");
    }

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
    if (stroke) {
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
  } else if (!strcmp(name, "transform") || !strcmp(name, "opacity")) {
    bundle_fatal("unsupported SVG attribute %s", name);
  }
}

static void clear_image(SvgImage *image) {
  for (size_t i = 0; i < image->count; i++) {
    free(image->paths[i].points);
  }
  free(image->paths);
  *image = (SvgImage){0};
}

void svg_dispose(SvgNode *s) {
  if (s) {
    free(s->path.points);
    free(s->path_data);
    clear_image(&s->image);
    free(s);
  }
}

static uint32_t paint(uint32_t color, double alpha, unsigned long inherited) {
  if (color == 1) {
    color = 0xff000000u | (uint32_t)inherited;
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
  return ((uint32_t)style_background_alpha(style->fill) << 24) |
         (uint32_t)(style->fill & 0xffffffu);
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

static void shape_layout(Bundle *b, int id, SvgImage *image, const SvgNode *parent,
                         int x, int y, int width, int height, double sx, double sy,
                         double ox, double oy, unsigned long inherited) {
  Node *node = &b->node[id];
  if (node->tag == UI_TAG_title) {
    return;
  }
  SvgNode *shape = node->svg;
  if (!shape || shape->kind == SvgRoot || (*node->text && shape->kind != SvgText)) {
    bundle_fatal("unsupported SVG child");
  }
  if (shape->kind == SvgText) {
    const Style *style = &b->style[node->style_id];
    if ((style->flags & STYLE_DISPLAY) && style->display == STYLE_DISPLAY_NONE) {
      return;
    }
    TextFont font = {style->font, (int)lround((style->size ? style->size : 16) * sy),
                     style->weight, style->italic, 0};
    int width = text_font_width(font, node->text);
    double left = x + ox + shape->x * sx -
                  (shape->anchor == 1   ? width / 2.0
                   : shape->anchor == 2 ? width
                                        : 0);
    double top = y + oy + shape->y * sy - font.size * 0.8;
    unsigned long text_color = (style->flags & STYLE_COLOR) ? style->color : inherited;
    uint32_t fill = paint(
        resolved_fill(style, shape, parent),
        shape->paint_flags & 4 ? shape->fill_alpha : parent->fill_alpha, text_color);
    node->x = (int)lround(left);
    node->y = (int)lround(top);
    node->w = width;
    node->h = font.size;
    shape->text_size = font.size;
    shape->text_fill = fill;
    shape->placed = 1;
    return;
  }
  Style *style = &b->style[node->style_id];
  if ((style->flags & STYLE_DISPLAY) && style->display == STYLE_DISPLAY_NONE) {
    return;
  }
  if (shape->kind == SvgGroup) {
    SvgNode merged = *shape;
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
      shape_layout(b, node->kids[i], image, &merged, x, y, width, height, sx, sy, ox,
                   oy, inherited);
    }
    return;
  }
  if (node->nkids) {
    bundle_fatal("SVG shape cannot have children");
  }
  if (shape->path_data) {
    double tolerance = 0.2 / fmax(sx, sy);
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
    rectangle(shape, sx, sy);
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
      (float)sqrt((sx * sx + sy * sy) / 2);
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
    local[0] = (SvgPoint){shape->cx, shape->cy, 0};
    local[1] = (SvgPoint){shape->r, shape->r, 0};
    path.points = local;
    path.count = 2;
    path.ellipse = 1;
  } else {
    path.closed = shape->kind == SvgPolygon;
  }
  if (!path.count) {
    return;
  }
  SvgPoint *points = allocate(path.count, sizeof *points);
  double left = width, top = height, right = 0, bottom = 0;
  for (size_t p = 0; p < path.count; p++) {
    points[p] = (SvgPoint){path.points[p].x * sx + (path.ellipse && p == 1 ? 0 : ox),
                           path.points[p].y * sy + (path.ellipse && p == 1 ? 0 : oy),
                           path.points[p].move};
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
      layout_add_text(
          b, node->x, node->y, shape->text_size, style->font, style->weight,
          style->italic,
          style_background_color(shape->text_fill & 0xffffffu, shape->text_fill >> 24),
          node->text);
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
  double sx = 1, sy = 1, ox = 0, oy = 0;
  if (s->viewbox) {
    sx = width / s->box[2];
    sy = height / s->box[3];
    sx = sy = fmin(sx, sy);
    ox = (width - s->box[2] * sx) / 2 - s->box[0] * sx;
    oy = (height - s->box[3] * sy) / 2 - s->box[1] * sy;
  }
  s->image.paths = allocate(shape_count(b, root), sizeof *s->image.paths);
  const Style *root_style = &b->style[root->style_id];
  SvgNode parent = *s;
  if ((root_style->fill_set & 4) ||
      ((root_style->fill_set & 3) && !(s->paint_flags & 1))) {
    parent.path.fill = css_fill(root_style);
  } else if (!(s->paint_flags & 1)) {
    parent.path.fill = 0xff000000u;
  }
  for (int i = 0; i < root->nkids; i++) {
    shape_layout(b, root->kids[i], &s->image, &parent, x, y, width, height, sx, sy, ox,
                 oy, inherited);
  }
  if (b->scene.nimage >= MAX_IMAGE || b->scene.npaint >= MAX_PAINT) {
    bundle_fatal("too many SVG images");
  }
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
