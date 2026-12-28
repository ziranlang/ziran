#include "gradient.h"
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#define GRADIENT_PI 3.14159265358979323846

typedef struct {
  const char *start;
  size_t length;
} Slice;

static int copy(Slice s, char *out, size_t capacity) {
  if (s.length >= capacity) {
    return 0;
  }
  memcpy(out, s.start, s.length);
  out[s.length] = 0;
  return 1;
}

/* Commas and spaces inside functions/strings do not split components. */
static int parts(const char *text, int comma, Slice *out, unsigned capacity) {
  const char *cursor = text, *begin = NULL, *end = NULL;
  int closing[32], depth = 0, after_comma = 0;
  unsigned count = 0;
  for (;;) {
    CssLexeme token;
    css_token_next(&cursor, &token);
    int kind = token.kind;
    if (token.truncated || kind == CSS_TOKEN_BAD_STRING || kind == CSS_TOKEN_BAD_URL) {
      return -1;
    }
    if (!kind || (!depth && (comma ? kind == ',' : kind == CSS_TOKEN_WHITESPACE))) {
      if (begin) {
        if (count == capacity) {
          return -1;
        }
        out[count++] = (Slice){begin, (size_t)(end - begin)};
        begin = end = NULL;
      } else if (comma && kind == ',') {
        return -1;
      }
      if (!kind) {
        return depth || after_comma ? -1 : (int)count;
      }
      if (comma) {
        after_comma = 1;
      }
      continue;
    }
    if (!depth && !begin && kind == CSS_TOKEN_WHITESPACE) {
      continue;
    }
    if (!begin) {
      begin = token.start;
      after_comma = 0;
    }
    if (kind == '(' || kind == '[' || kind == '{' || kind == CSS_TOKEN_FUNCTION) {
      if (depth == 32) {
        return -1;
      }
      closing[depth++] = kind == '[' ? ']' : kind == '{' ? '}' : ')';
    } else if (kind == ')' || kind == ']' || kind == '}') {
      if (!depth || kind != closing[--depth]) {
        return -1;
      }
    }
    if (kind != CSS_TOKEN_WHITESPACE) {
      end = cursor;
    }
  }
}

static int keyword(Slice s, const char *name) {
  char text[128];
  const char *cursor = text;
  CssLexeme token;
  if (!copy(s, text, sizeof text)) {
    return 0;
  }
  css_token_next(&cursor, &token);
  return token.kind == CSS_TOKEN_IDENT && !token.truncated &&
         !strcasecmp(token.text, name) && !*cursor;
}

static int numeric(Slice s, const CssNumericContext *context, int angle,
                   CssNumeric *out) {
  char text[512];
  CssNumeric value;
  if (!copy(s, text, sizeof text) || !css_numeric_read(text, context, &value) ||
      fabs(value.value) > 1e9) {
    return 0;
  }
  if (value.unit == CSS_NUM_NUMBER && value.value == 0) {
    value.unit = angle ? CSS_NUM_DEG : CSS_NUM_PX;
  }
  if (value.unit != CSS_NUM_PERCENT &&
      value.unit != (angle ? CSS_NUM_DEG : CSS_NUM_PX)) {
    return 0;
  }
  *out = value;
  return 1;
}

static int position(Slice *tokens, int count, const CssNumericContext *context,
                    CssGradient *g) {
  if (count < 1 || count > 4) {
    return 0;
  }
  int assigned[2] = {0, 0};
  if (count <= 2) {
    int swapped = keyword(tokens[0], "top") || keyword(tokens[0], "bottom") ||
                  (count == 2 && keyword(tokens[0], "center") &&
                   (keyword(tokens[1], "left") || keyword(tokens[1], "right")));
    for (int i = 0; i < count; i++) {
      int axis = swapped ? 1 - i : i;
      if (keyword(tokens[i], "center")) {
        g->center[axis] = (CssNumeric){50, CSS_NUM_PERCENT};
      } else if (keyword(tokens[i], axis ? "top" : "left")) {
        g->center[axis] = (CssNumeric){0, CSS_NUM_PERCENT};
      } else if (keyword(tokens[i], axis ? "bottom" : "right")) {
        g->center[axis] = (CssNumeric){100, CSS_NUM_PERCENT};
      } else if (swapped || !numeric(tokens[i], context, 0, &g->center[axis])) {
        return 0;
      }
    }
    return 1;
  }
  for (int i = 0; i < count; i++) {
    if (keyword(tokens[i], "center")) {
      int axis = assigned[0]   ? 1
                 : assigned[1] ? 0
                 : i + 1 < count && (keyword(tokens[i + 1], "left") ||
                                     keyword(tokens[i + 1], "right"))
                     ? 1
                     : 0;
      if (assigned[axis]) {
        return 0;
      }
      assigned[axis] = 1;
      g->center[axis] = (CssNumeric){50, CSS_NUM_PERCENT};
      continue;
    }
    int axis = keyword(tokens[i], "left") || keyword(tokens[i], "right")   ? 0
               : keyword(tokens[i], "top") || keyword(tokens[i], "bottom") ? 1
                                                                           : -1;
    if (axis < 0 || assigned[axis]) {
      return 0;
    }
    assigned[axis] = 1;
    g->from_end[axis] = keyword(tokens[i], axis ? "bottom" : "right");
    g->center[axis] = (CssNumeric){0, CSS_NUM_PX};
    if (i + 1 < count) {
      CssNumeric offset;
      if (numeric(tokens[i + 1], context, 0, &offset)) {
        g->center[axis] = offset;
        i++;
      }
    }
  }
  return assigned[0] && assigned[1];
}

int css_position_read(const char *text, const CssNumericContext *ctx, CssNumeric out[2],
                      unsigned char end[2]) {
  Slice tokens[4];
  int n = parts(text, 0, tokens, 4);
  CssGradient g = {0};
  g.center[0] = g.center[1] = (CssNumeric){50, CSS_NUM_PERCENT};
  if (!position(tokens, n, ctx, &g)) {
    return 0;
  }
  memcpy(out, g.center, sizeof g.center);
  memcpy(end, g.from_end, sizeof g.from_end);
  return 1;
}

static int prelude(Slice slice, const CssNumericContext *context, CssGradient *g) {
  char text[512];
  Slice tokens[16];
  if (!copy(slice, text, sizeof text)) {
    return 0;
  }
  int count = parts(text, 0, tokens, 16);
  if (count < 1) {
    return 0;
  }
  /* Explicit interpolation is shared by all three image functions. */
  for (int i = 0; i < count; i++) {
    if (keyword(tokens[i], "in")) {
      if (i + 1 >= count ||
          (!keyword(tokens[i + 1], "srgb") && !keyword(tokens[i + 1], "srgb-linear"))) {
        return 0;
      }
      g->linear_light = keyword(tokens[i + 1], "srgb-linear");
      memmove(tokens + i, tokens + i + 2, (size_t)(count - i - 2) * sizeof *tokens);
      count -= 2;
      for (int j = 0; j < count; j++) {
        if (keyword(tokens[j], "in")) {
          return 0;
        }
      }
      break;
    }
  }
  if (!count) {
    return 1;
  }
  if (g->kind == 0) {
    if (count == 1) {
      CssNumeric angle;
      if (!numeric(tokens[0], context, 1, &angle) || angle.unit != CSS_NUM_DEG) {
        return 0;
      }
      g->angle = angle.value;
      return 1;
    }
    if (count < 2 || count > 3 || !keyword(tokens[0], "to")) {
      return 0;
    }
    for (int i = 1; i < count; i++) {
      int x = keyword(tokens[i], "left") ? -1 : keyword(tokens[i], "right") ? 1 : 0;
      int y = keyword(tokens[i], "top") ? -1 : keyword(tokens[i], "bottom") ? 1 : 0;
      if ((!x && !y) || (x && g->direction_x) || (y && g->direction_y)) {
        return 0;
      }
      g->direction_x += x;
      g->direction_y += y;
    }
    return 1;
  }
  int at = count;
  for (int i = 0; i < count; i++) {
    if (keyword(tokens[i], "at")) {
      at = i;
      break;
    }
  }
  if (at < count && !position(tokens + at + 1, count - at - 1, context, g)) {
    return 0;
  }
  count = at;
  if (g->kind == 2) {
    if (!count) {
      return 1;
    }
    CssNumeric angle;
    if (count != 2 || !keyword(tokens[0], "from") ||
        !numeric(tokens[1], context, 1, &angle) || angle.unit != CSS_NUM_DEG) {
      return 0;
    }
    g->angle = angle.value;
    return 1;
  }
  int shape = 0, extent = 0, radii = 0;
  for (int i = 0; i < count; i++) {
    if (keyword(tokens[i], "circle") || keyword(tokens[i], "ellipse")) {
      if (shape++) {
        return 0;
      }
      g->circle = keyword(tokens[i], "circle");
      continue;
    }
    static const char *const extents[] = {"farthest-corner", "closest-side",
                                          "farthest-side", "closest-corner"};
    int found = 0;
    for (int k = 0; k < 4; k++) {
      if (keyword(tokens[i], extents[k])) {
        if (extent++ || radii) {
          return 0;
        }
        g->extent = k;
        found = 1;
        break;
      }
    }
    if (found) {
      continue;
    }
    if (extent || radii == 2 || !numeric(tokens[i], context, 0, &g->radius[radii]) ||
        g->radius[radii].value < 0) {
      return 0;
    }
    radii++;
  }
  if (radii) {
    if ((shape && g->circle && radii != 1) || (shape && !g->circle && radii != 2) ||
        (radii == 1 && g->radius[0].unit == CSS_NUM_PERCENT)) {
      return 0;
    }
    g->circle = radii == 1;
    g->explicit_size = 1;
    if (radii == 1) {
      g->radius[1] = g->radius[0];
    }
  }
  return 1;
}

static int stop(Slice slice, const Style *style, const Style *parent,
                const CssNumericContext *context, CssGradient *g) {
  char text[512], color_text[512];
  Slice tokens[4];
  if (!copy(slice, text, sizeof text)) {
    return 0;
  }
  int count = parts(text, 0, tokens, 4);
  if (count < 1 || count > 3 || !copy(tokens[0], color_text, sizeof color_text)) {
    return 0;
  }
  unsigned rgb, alpha;
  if (!css_color(color_text, style, parent, &rgb, &alpha)) {
    if (count != 1 || !g->count || g->stops[g->count - 1].hinted ||
        !numeric(tokens[0], context, g->kind == 2, &g->stops[g->count - 1].hint)) {
      return 0;
    }
    g->stops[g->count - 1].hinted = 1;
    return 1;
  }
  unsigned number = count == 3 ? 2 : 1;
  if (g->count + number > CSS_GRADIENT_STOPS) {
    return 0;
  }
  for (unsigned i = 0; i < number; i++) {
    CssGradientStop value = {.color = (alpha << 24) | rgb};
    if (count > 1) {
      if (!numeric(tokens[1 + i], context, g->kind == 2, &value.position)) {
        return 0;
      }
      value.positioned = 1;
    }
    g->stops[g->count++] = value;
  }
  return 1;
}

int css_gradient_read(const char *text, const Style *style, const Style *parent,
                      const CssNumericContext *context, CssGradient *out) {
  if (!text || !out || strlen(text) >= 4096) {
    return 0;
  }
  const char *cursor = text, *begin;
  CssLexeme token;
  do {
    css_token_next(&cursor, &token);
  } while (token.kind == CSS_TOKEN_WHITESPACE);
  if (token.kind != CSS_TOKEN_FUNCTION || token.truncated) {
    return 0;
  }
  CssGradient g = {.angle = 180,
                   .center = {{50, CSS_NUM_PERCENT}, {50, CSS_NUM_PERCENT}}};
  const char *name = token.text;
  if (!strncasecmp(name, "repeating-", 10)) {
    g.repeating = 1;
    name += 10;
  }
  if (!strcasecmp(name, "linear-gradient")) {
    g.kind = 0;
  } else if (!strcasecmp(name, "radial-gradient")) {
    g.kind = 1;
  } else if (!strcasecmp(name, "conic-gradient")) {
    g.kind = 2;
    g.angle = 0;
  } else {
    return 0;
  }
  begin = cursor;
  int depth = 1;
  while (depth) {
    css_token_next(&cursor, &token);
    if (!token.kind || token.kind == CSS_TOKEN_BAD_STRING ||
        token.kind == CSS_TOKEN_BAD_URL || token.truncated) {
      return 0;
    }
    if (token.kind == CSS_TOKEN_FUNCTION || token.kind == '(') {
      if (++depth > 32) {
        return 0;
      }
    } else if (token.kind == ')') {
      depth--;
    }
  }
  size_t length = (size_t)(token.start - begin);
  do {
    css_token_next(&cursor, &token);
  } while (token.kind == CSS_TOKEN_WHITESPACE);
  if (token.kind) {
    return 0;
  }
  char content[4096];
  memcpy(content, begin, length);
  content[length] = 0;
  Slice segments[CSS_GRADIENT_STOPS + 1];
  int count = parts(content, 1, segments, CSS_GRADIENT_STOPS + 1);
  if (count < 2) {
    return 0;
  }
  int first = 0;
  CssGradient candidate = g;
  if (prelude(segments[0], context, &candidate)) {
    g = candidate;
    first = 1;
  }
  for (int i = first; i < count; i++) {
    if (!stop(segments[i], style, parent, context, &g)) {
      return 0;
    }
  }
  if (g.count < 2 || g.stops[g.count - 1].hinted) {
    return 0;
  }
  *out = g;
  return 1;
}

static double resolve(CssNumeric value, double extent, int angular) {
  return value.unit == CSS_NUM_PERCENT ? value.value * extent / 100
         : angular                     ? value.value / 360
                                       : value.value;
}

int css_gradient_prepare(const CssGradient *g, double width, double height,
                         CssGradientPaint *out) {
  if (!g || !out || !isfinite(width) || !isfinite(height) || width <= 0 ||
      height <= 0 || width > 1e9 || height > 1e9 || g->count < 2 ||
      g->count > CSS_GRADIENT_STOPS) {
    return 0;
  }
  CssGradientPaint p = {.gradient = g};
  p.center_x = resolve(g->center[0], width, 0);
  p.center_y = resolve(g->center[1], height, 0);
  if (g->from_end[0]) {
    p.center_x = width - p.center_x;
  }
  if (g->from_end[1]) {
    p.center_y = height - p.center_y;
  }
  if (!g->kind) {
    if (g->direction_x && g->direction_y) {
      double diagonal = hypot(width, height);
      p.axis_x = g->direction_x * height / diagonal;
      p.axis_y = g->direction_y * width / diagonal;
    } else if (g->direction_x || g->direction_y) {
      p.axis_x = g->direction_x;
      p.axis_y = g->direction_y;
    } else {
      double degrees = fmod(g->angle, 360);
      double angle = degrees * GRADIENT_PI / 180;
      p.axis_x = fabs(degrees) == 180 ? 0 : sin(angle);
      p.axis_y = -cos(angle);
    }
    p.center_x = width / 2;
    p.center_y = height / 2;
    p.length = fabs(width * p.axis_x) + fabs(height * p.axis_y);
  } else if (g->kind == 1) {
    double near_x = fmin(fabs(p.center_x), fabs(width - p.center_x));
    double near_y = fmin(fabs(p.center_y), fabs(height - p.center_y));
    double far_x = fmax(fabs(p.center_x), fabs(width - p.center_x));
    double far_y = fmax(fabs(p.center_y), fabs(height - p.center_y));
    int near = g->extent == 1 || g->extent == 3;
    p.radius_x = near ? near_x : far_x;
    p.radius_y = near ? near_y : far_y;
    if (g->explicit_size) {
      p.radius_x = resolve(g->radius[0], width, 0);
      p.radius_y = resolve(g->radius[1], height, 0);
    } else if (g->circle) {
      p.radius_x = p.radius_y = g->extent == 1   ? fmin(near_x, near_y)
                                : g->extent == 2 ? fmax(far_x, far_y)
                                                 : hypot(p.radius_x, p.radius_y);
    } else if (g->extent == 0 || g->extent == 3) {
      p.radius_x *= sqrt(2);
      p.radius_y *= sqrt(2);
    }
    p.length = p.radius_x;
  } else {
    p.length = 1;
  }
  double extent = g->kind == 2 ? 1 : p.length;
  if (extent <= 0) {
    extent = 1; /* Degenerate images use the final stop below. */
  }
  for (unsigned i = 0; i < g->count; i++) {
    p.positions[i] = g->stops[i].positioned
                         ? resolve(g->stops[i].position, extent, g->kind == 2)
                         : NAN;
    p.hints[i] = NAN;
  }
  if (isnan(p.positions[0])) {
    p.positions[0] = 0;
  }
  if (isnan(p.positions[g->count - 1])) {
    p.positions[g->count - 1] = extent;
  }
  unsigned previous = 0;
  for (unsigned i = 1; i < g->count; i++) {
    if (isnan(p.positions[i])) {
      continue;
    }
    p.positions[i] = fmax(p.positions[i], p.positions[previous]);
    for (unsigned j = previous + 1; j < i; j++) {
      p.positions[j] =
          p.positions[previous] +
          (p.positions[i] - p.positions[previous]) * (j - previous) / (i - previous);
    }
    previous = i;
  }
  for (unsigned i = 0; i + 1 < g->count; i++) {
    if (g->stops[i].hinted) {
      double hint = resolve(g->stops[i].hint, extent, g->kind == 2);
      p.hints[i] = fmin(p.positions[i + 1], fmax(p.positions[i], hint));
    }
  }
  *out = p;
  return 1;
}

static double decode(double v) {
  return v <= .04045 ? v / 12.92 : pow((v + .055) / 1.055, 2.4);
}

static double encode(double v) {
  return v <= .0031308 ? v * 12.92 : 1.055 * pow(v, 1 / 2.4) - .055;
}

/* CSS Images 3, repeating-gradient average for subpixel/zero periods. */
static uint32_t average(const CssGradientPaint *p) {
  const CssGradient *g = p->gradient;
  double total = p->positions[g->count - 1] - p->positions[0];
  double alpha = 0, channels[3] = {0};
  for (unsigned i = 0; i + 1 < g->count; i++) {
    double weight = total > 0 ? (p->positions[i + 1] - p->positions[i]) / total / 2
                              : .5 / (g->count - 1);
    for (unsigned j = i; j <= i + 1; j++) {
      uint32_t color = g->stops[j].color;
      double a = (color >> 24) / 255.0;
      alpha += a * weight;
      for (int channel = 0; channel < 3; channel++) {
        double c = ((color >> (channel * 8)) & 255) / 255.0;
        channels[channel] += (g->linear_light ? decode(c) : c) * a * weight;
      }
    }
  }
  uint32_t result = (uint32_t)lround(alpha * 255) << 24;
  for (int channel = 0; channel < 3; channel++) {
    double c = alpha > 0 ? channels[channel] / alpha : 0;
    if (g->linear_light) {
      c = encode(c);
    }
    result |= (uint32_t)lround(fmin(1, fmax(0, c)) * 255) << (channel * 8);
  }
  return result;
}

uint32_t css_gradient_sample(const CssGradientPaint *p, double x, double y) {
  const CssGradient *g = p->gradient;
  long double position;
  if (!isfinite(x) || !isfinite(y)) {
    return 0;
  }
  double period = p->positions[g->count - 1] - p->positions[0];
  if (g->repeating && (period <= 0 || (g->kind != 2 && period < .5))) {
    return average(p);
  }
  if (!g->kind) {
    position = ((long double)x - p->center_x) * p->axis_x +
               ((long double)y - p->center_y) * p->axis_y + p->length / 2;
  } else if (g->kind == 1) {
    if (p->radius_x <= 0 || p->radius_y <= 0) {
      return g->repeating ? average(p) : g->stops[g->count - 1].color;
    }
    position = hypotl((long double)x - p->center_x,
                      ((long double)y - p->center_y) * p->radius_x / p->radius_y);
  } else {
    position =
        atan2(x - p->center_x, p->center_y - y) / (2 * GRADIENT_PI) - g->angle / 360;
    position -= floorl(position);
  }
  double first = p->positions[0], last = p->positions[g->count - 1];
  if (g->repeating) {
    double period = last - first;
    if (period <= 0) {
      return g->stops[g->count - 1].color;
    }
    position = first + fmodl(position - first, period);
    if (position < first) {
      position += period;
    }
  }
  if (position < first) {
    return g->stops[0].color;
  }
  unsigned right = 1;
  while (right < g->count && position >= p->positions[right]) {
    right++;
  }
  if (right == g->count) {
    return g->stops[g->count - 1].color;
  }
  unsigned left = right - 1;
  double length = p->positions[right] - p->positions[left];
  double fraction = length > 0 ? (position - p->positions[left]) / length : 1;
  if (!isnan(p->hints[left]) && length > 0) {
    double hint = (p->hints[left] - p->positions[left]) / length;
    fraction = hint <= 0 ? 1 : hint >= 1 ? 0 : pow(fraction, log(.5) / log(hint));
  }
  uint32_t a = g->stops[left].color, b = g->stops[right].color;
  double alpha_a = (a >> 24) / 255.0, alpha_b = (b >> 24) / 255.0;
  double alpha = alpha_a * (1 - fraction) + alpha_b * fraction;
  uint32_t result = (uint32_t)lround(alpha * 255) << 24;
  for (int shift = 0; shift < 24; shift += 8) {
    double ca = ((a >> shift) & 255) / 255.0, cb = ((b >> shift) & 255) / 255.0;
    if (g->linear_light) {
      ca = decode(ca);
      cb = decode(cb);
    }
    double c = alpha > 0
                   ? (ca * alpha_a * (1 - fraction) + cb * alpha_b * fraction) / alpha
                   : 0;
    if (g->linear_light) {
      c = encode(c);
    }
    result |= (uint32_t)lround(fmin(1, fmax(0, c)) * 255) << shift;
  }
  return result;
}

/* The pair of stops around the pixel X,Y of a linear gradient. */
static unsigned linear_stop(const CssGradientPaint *p, double x, double y) {
  long double position = ((long double)x - p->center_x) * p->axis_x +
                         ((long double)y - p->center_y) * p->axis_y + p->length / 2;
  unsigned stop = 0;
  while (stop < p->gradient->count && position >= p->positions[stop]) {
    stop++;
  }
  return stop;
}

/* Between two stops each channel only rises or only falls. Pixels between two of one
 * color have that color too. */
static void linear_run(const CssGradientPaint *p, double x, double y, unsigned from,
                       unsigned to, uint32_t *pixels) {
  while (to - from > 1) {
    if (pixels[from] == pixels[to] &&
        linear_stop(p, x + from, y) == linear_stop(p, x + to, y)) {
      for (unsigned i = from + 1; i < to; i++) {
        pixels[i] = pixels[from];
      }
      return;
    }
    unsigned middle = from + (to - from) / 2;
    pixels[middle] = css_gradient_sample(p, x + middle, y);
    linear_run(p, x, y, from, middle, pixels);
    from = middle;
  }
}

void css_gradient_row(const CssGradientPaint *p, double x, double y, unsigned count,
                      uint32_t *pixels) {
  if (count && !p->gradient->kind && !p->gradient->repeating) {
    pixels[0] = css_gradient_sample(p, x, y);
    pixels[count - 1] = css_gradient_sample(p, x + count - 1, y);
    linear_run(p, x, y, 0, count - 1, pixels);
    return;
  }
  for (unsigned i = 0; i < count; i++) {
    pixels[i] = css_gradient_sample(p, x + i, y);
  }
}

void css_gradient_raster(const CssGradientPaint *p, int x, int y, unsigned width,
                         unsigned height, uint32_t *pixels, unsigned stride,
                         int premultiply) {
  for (unsigned row = 0; row < height; row++) {
    for (unsigned column = 0; column < width; column++) {
      uint32_t color =
          css_gradient_sample(p, (double)x + column + .5, (double)y + row + .5);
      if (premultiply) {
        unsigned alpha = color >> 24;
        color = (alpha << 24) | ((((color >> 16) & 255) * alpha + 127) / 255 << 16) |
                ((((color >> 8) & 255) * alpha + 127) / 255 << 8) |
                (((color & 255) * alpha + 127) / 255);
      }
      pixels[row * stride + column] = color;
    }
  }
}

typedef struct GradientEntry {
  struct GradientEntry *next;
  CssGradient image;
  CssNumericContext context;
  unsigned long color, parent_color;
  unsigned flags, parent_flags;
  char text[];
} GradientEntry;

typedef struct UrlEntry {
  struct UrlEntry *next;
  char url[];
} UrlEntry;

static GradientEntry *images;
static UrlEntry *urls;

static int parse_url(const char *value, char out[512]) {
  const char *cursor = value;
  CssLexeme token, end;
  do {
    css_token_next(&cursor, &token);
  } while (token.kind == CSS_TOKEN_WHITESPACE);
  if (token.kind == CSS_TOKEN_FUNCTION && !strcasecmp(token.text, "url")) {
    do {
      css_token_next(&cursor, &token);
    } while (token.kind == CSS_TOKEN_WHITESPACE);
    if (token.kind != CSS_TOKEN_STRING || token.truncated || !*token.text) {
      return 0;
    }
    do {
      css_token_next(&cursor, &end);
    } while (end.kind == CSS_TOKEN_WHITESPACE);
    if (end.kind != ')') {
      return 0;
    }
  } else if (token.kind != CSS_TOKEN_URL || token.truncated || !*token.text) {
    return 0;
  }
  do {
    css_token_next(&cursor, &end);
  } while (end.kind == CSS_TOKEN_WHITESPACE);
  if (end.kind) {
    return 0;
  }
  snprintf(out, 512, "%s", token.text);
  return 1;
}

static const char *intern_url(const char *url) {
  for (UrlEntry *entry = urls; entry; entry = entry->next) {
    if (!strcmp(entry->url, url)) {
      return entry->url;
    }
  }
  size_t length = strlen(url);
  UrlEntry *entry = malloc(sizeof *entry + length + 1);
  if (!entry) {
    return NULL;
  }
  memcpy(entry->url, url, length + 1);
  entry->next = urls;
  urls = entry;
  return entry->url;
}

void css_gradient_reset(void) {
  while (images) {
    GradientEntry *next = images->next;
    free(images);
    images = next;
  }
  while (urls) {
    UrlEntry *next = urls->next;
    free(urls);
    urls = next;
  }
}

int css_gradient_declaration(const char *property, const char *value, Style *style,
                             const Style *parent, const CssNumericContext *context,
                             int dry_run) {
  int shorthand = !strcasecmp(property, "background");
  if (!shorthand && strcasecmp(property, "background-image")) {
    return 0;
  }
  if (!strcasecmp(value, "inherit")) {
    style->background_gradient = parent ? parent->background_gradient : NULL;
    style->background_image = parent ? parent->background_image : NULL;
    if (shorthand) {
      style->bg = parent && (parent->flags & STYLE_BG) ? parent->bg : STYLE_TRANSPARENT;
      style->flags |= STYLE_BG;
    }
    return 1;
  }
  if (!strcasecmp(value, "none") || !strcasecmp(value, "initial") ||
      !strcasecmp(value, "unset") || !strcasecmp(value, "revert")) {
    style->background_gradient = NULL;
    style->background_image = NULL;
    if (shorthand) {
      style->bg = STYLE_TRANSPARENT;
      style->flags |= STYLE_BG;
    }
    return 1;
  }
  char url[512];
  if (parse_url(value, url)) {
    if (dry_run) {
      return 1;
    }
    const char *interned = intern_url(url);
    if (!interned) {
      return -1;
    }
    style->background_gradient = NULL;
    style->background_image = interned;
    if (shorthand) {
      style->bg = STYLE_TRANSPARENT;
      style->flags |= STYLE_BG;
    }
    return 1;
  }
  CssGradient image;
  if (!css_gradient_read(value, style, parent, context, &image)) {
    return shorthand ? 0 : -1;
  }
  if (dry_run) {
    return 1;
  }
  unsigned flags = style->flags & STYLE_COLOR;
  unsigned parent_flags = parent ? parent->flags & STYLE_COLOR : 0;
  unsigned long parent_color = parent ? parent->color : 0;
  GradientEntry *entry;
  for (entry = images; entry; entry = entry->next) {
    if (!strcmp(entry->text, value) && entry->color == style->color &&
        entry->parent_color == parent_color && entry->flags == flags &&
        entry->parent_flags == parent_flags && entry->context.em == context->em &&
        entry->context.rem == context->rem &&
        entry->context.viewport_width == context->viewport_width &&
        entry->context.viewport_height == context->viewport_height) {
      break;
    }
  }
  if (!entry) {
    size_t length = strlen(value);
    entry = malloc(sizeof *entry + length + 1);
    if (!entry) {
      return -1;
    }
    entry->image = image;
    entry->context = *context;
    entry->color = style->color;
    entry->parent_color = parent_color;
    entry->flags = flags;
    entry->parent_flags = parent_flags;
    memcpy(entry->text, value, length + 1);
    entry->next = images;
    images = entry;
  }
  style->background_gradient = &entry->image;
  style->background_image = NULL;
  if (shorthand) {
    style->bg = STYLE_TRANSPARENT;
    style->flags |= STYLE_BG;
  }
  return 1;
}
