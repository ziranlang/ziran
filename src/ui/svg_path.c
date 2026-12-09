#include "svg_path.h"
#include "../numeric_text.h"
#include "../bundle_internal.h"
#include <ctype.h>
#include <math.h>
#include <stdlib.h>

typedef struct {
  SvgPath *path;
  size_t capacity;
  double tolerance;
} Builder;

static void point(Builder *b, double x, double y, int move) {
  if (!isfinite(x) || !isfinite(y) || fabs(x) > 1000000 || fabs(y) > 1000000) {
    bundle_fatal("invalid SVG coordinate");
  }
  if (b->path->count == b->capacity) {
    size_t capacity = b->capacity ? b->capacity * 2 : 16;
    SvgPoint *points = realloc(b->path->points, capacity * sizeof *points);
    if (!points) {
      bundle_fatal("cannot allocate SVG path");
    }
    b->path->points = points;
    b->capacity = capacity;
  }
  b->path->points[b->path->count++] = (SvgPoint){(float)x, (float)y, (float)move};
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

static void separator(const char **s) {
  while (isspace((unsigned char)**s)) {
    (*s)++;
  }
  if (**s == ',') {
    (*s)++;
  }
}

static int flag(const char **s) {
  while (isspace((unsigned char)**s)) {
    (*s)++;
  }
  if (**s != '0' && **s != '1') {
    bundle_fatal("SVG arc flags must be zero or one");
  }
  return *(*s)++ - '0';
}

/* SVG 2 endpoint-to-center conversion, including radius correction. Flatten
 * in user coordinates with a screen-space error bound chosen by the layout. */
static void arc(Builder *b, double x1, double y1, double rx, double ry, double degrees,
                int large, int sweep, double x2, double y2) {
  if (x1 == x2 && y1 == y2) {
    return;
  }
  rx = fabs(rx);
  ry = fabs(ry);
  if (!rx || !ry) {
    point(b, x2, y2, 0);
    return;
  }
  const double pi = 3.14159265358979323846;
  double angle = fmod(degrees, 360) * pi / 180, c = cos(angle), s = sin(angle);
  double dx = (x1 - x2) / 2, dy = (y1 - y2) / 2, xp = c * dx + s * dy,
         yp = -s * dx + c * dy;
  double scale = hypot(xp / rx, yp / ry);
  if (!isfinite(scale) || scale == 0) {
    bundle_fatal("SVG arc exceeds numeric range");
  }
  if (scale > 1) {
    rx *= scale;
    ry *= scale;
  }
  double u = xp / rx, v = yp / ry, lambda = u * u + v * v;
  if (!isfinite(rx) || !isfinite(ry) || !isfinite(lambda) || lambda <= 0) {
    bundle_fatal("SVG arc exceeds numeric range");
  }
  double factor = (large == sweep ? -1 : 1) * sqrt(fmax(0, (1 - lambda) / lambda));
  double cxp = factor * rx * v, cyp = -factor * ry * u;
  double cx = c * cxp - s * cyp + (x1 + x2) / 2, cy = s * cxp + c * cyp + (y1 + y2) / 2;
  double ux = (xp - cxp) / rx, uy = (yp - cyp) / ry, vx = (-xp - cxp) / rx,
         vy = (-yp - cyp) / ry;
  double start = atan2(uy, ux), delta = atan2(ux * vy - uy * vx, ux * vx + uy * vy);
  if (!sweep && delta > 0) {
    delta -= 2 * pi;
  }
  if (sweep && delta < 0) {
    delta += 2 * pi;
  }
  double radius = fmax(rx, ry), step = fmin(pi / 8, sqrt(8 * b->tolerance / radius));
  double pieces = ceil(fabs(delta) / step);
  if (!isfinite(pieces) || pieces > 1000000) {
    bundle_fatal("SVG arc geometry is too large");
  }
  int count = (int)fmax(1, pieces);
  for (int i = 1; i < count; i++) {
    double t = start + delta * i / count, tx = rx * cos(t), ty = ry * sin(t);
    point(b, c * tx - s * ty + cx, s * tx + c * ty + cy, 0);
  }
  point(b, x2, y2, 0);
}

void svg_path_parse(SvgPath *path, const char *p, double tolerance) {
  if (!isfinite(tolerance) || tolerance <= 0) {
    bundle_fatal("invalid SVG path tolerance");
  }
  free(path->points);
  path->points = NULL;
  path->count = 0;
  Builder b = {.path = path, .tolerance = tolerance};
  int command = 0;
  double x = 0, y = 0;
  while (1) {
    while (isspace((unsigned char)*p)) {
      p++;
    }
    if (!*p) {
      break;
    }
    if (isalpha((unsigned char)*p)) {
      command = *p++;
      if (command != 'M' && command != 'm' && command != 'L' && command != 'l' &&
          command != 'A' && command != 'a') {
        bundle_fatal("SVG path supports M, L and A commands only");
      }
    }
    if (!command || (!path->count && command != 'M' && command != 'm')) {
      bundle_fatal("SVG path must begin with M");
    }
    double rx = 0, ry = 0, rotation = 0;
    int large = 0, sweep = 0, is_arc = command == 'A' || command == 'a';
    if (is_arc) {
      rx = number(&p);
      separator(&p);
      ry = number(&p);
      separator(&p);
      rotation = number(&p);
      separator(&p);
      large = flag(&p);
      separator(&p);
      sweep = flag(&p);
      separator(&p);
    }
    double next_x = number(&p);
    separator(&p);
    double next_y = number(&p);
    if (command == 'm' || command == 'l' || command == 'a') {
      next_x += x;
      next_y += y;
    }
    if (is_arc) {
      arc(&b, x, y, rx, ry, rotation, large, sweep, next_x, next_y);
    } else {
      point(&b, next_x, next_y, command == 'M' || command == 'm');
    }
    x = next_x;
    y = next_y;
    if (command == 'M') {
      command = 'L';
    } else if (command == 'm') {
      command = 'l';
    }
    separator(&p);
  }
}
