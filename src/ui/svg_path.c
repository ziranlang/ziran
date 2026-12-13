#include "svg_path.h"
#include "../numeric_text.h"
#include "../bundle_internal.h"
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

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

/* Flattens a cubic Bezier from the current point; its error stays within the
 * tolerance by the second differences of its control polygon. */
static void cubic(Builder *b, double x0, double y0, double x1, double y1, double x2,
                  double y2, double x3, double y3) {
  double d1 = hypot(x0 - 2 * x1 + x2, y0 - 2 * y1 + y2);
  double d2 = hypot(x1 - 2 * x2 + x3, y1 - 2 * y2 + y3);
  double pieces = ceil(sqrt(fmax(d1, d2) * 0.75 / b->tolerance));
  if (!isfinite(pieces) || pieces > 1000000) {
    bundle_fatal("SVG curve geometry is too large");
  }
  int count = (int)fmax(1, pieces);
  for (int i = 1; i < count; i++) {
    double t = (double)i / count, u = 1 - t;
    double a = u * u * u, c = 3 * u * u * t, d = 3 * u * t * t, e = t * t * t;
    point(b, a * x0 + c * x1 + d * x2 + e * x3, a * y0 + c * y1 + d * y2 + e * y3, 0);
  }
  point(b, x3, y3, 0);
}

static int known(int command) {
  return command && strchr("MmLlHhVvCcSsQqTtAaZz", command) != NULL;
}

/* Replaces the path's points with the SVG path data P (all SVG 1.1 commands),
 * flattening curves and arcs to the tolerance. */
static void parse(SvgPath *path, const char *p, double tolerance) {
  if (!isfinite(tolerance) || tolerance <= 0) {
    bundle_fatal("invalid SVG path tolerance");
  }
  free(path->points);
  path->points = NULL;
  path->count = 0;
  Builder b = {.path = path, .tolerance = tolerance};
  int command = 0, previous = 0;
  double x = 0, y = 0, start_x = 0, start_y = 0, control_x = 0, control_y = 0;
  while (1) {
    while (isspace((unsigned char)*p) || *p == ',') {
      p++;
    }
    if (!*p) {
      break;
    }
    if (isalpha((unsigned char)*p)) {
      command = *p++;
      if (!known(command)) {
        bundle_fatal("unknown SVG path command");
      }
    }
    if (!command || (!path->count && command != 'M' && command != 'm')) {
      bundle_fatal("SVG path must begin with M");
    }
    int relative = islower(command), upper = toupper(command);
    double dx = relative ? x : 0, dy = relative ? y : 0;
    if (upper == 'Z') {
      point(&b, start_x, start_y, 0);
      x = start_x;
      y = start_y;
      previous = 'Z';
      command = 0;
      continue;
    }
    if (upper == 'M' || upper == 'L' || upper == 'T') {
      double next_x = number(&p) + dx;
      separator(&p);
      double next_y = number(&p) + dy;
      if (upper == 'T') {
        double qx = previous == 'Q' || previous == 'T' ? 2 * x - control_x : x;
        double qy = previous == 'Q' || previous == 'T' ? 2 * y - control_y : y;
        cubic(&b, x, y, x + 2.0 / 3 * (qx - x), y + 2.0 / 3 * (qy - y),
              next_x + 2.0 / 3 * (qx - next_x), next_y + 2.0 / 3 * (qy - next_y),
              next_x, next_y);
        control_x = qx;
        control_y = qy;
      } else {
        point(&b, next_x, next_y, upper == 'M');
      }
      if (upper == 'M') {
        start_x = next_x;
        start_y = next_y;
        command = relative ? 'l' : 'L';
      }
      x = next_x;
      y = next_y;
    } else if (upper == 'H' || upper == 'V') {
      double value = number(&p);
      if (upper == 'H') {
        x = value + dx;
      } else {
        y = value + dy;
      }
      point(&b, x, y, 0);
    } else if (upper == 'C' || upper == 'S' || upper == 'Q') {
      double x1, y1;
      if (upper == 'S') {
        x1 = previous == 'C' || previous == 'S' ? 2 * x - control_x : x;
        y1 = previous == 'C' || previous == 'S' ? 2 * y - control_y : y;
      } else {
        x1 = number(&p) + dx;
        separator(&p);
        y1 = number(&p) + dy;
        separator(&p);
      }
      double x2 = upper == 'Q' ? x1 : number(&p) + dx;
      if (upper != 'Q') {
        separator(&p);
      }
      double y2 = upper == 'Q' ? y1 : number(&p) + dy;
      if (upper != 'Q') {
        separator(&p);
      }
      double next_x = number(&p) + dx;
      separator(&p);
      double next_y = number(&p) + dy;
      if (upper == 'Q') {
        cubic(&b, x, y, x + 2.0 / 3 * (x1 - x), y + 2.0 / 3 * (y1 - y),
              next_x + 2.0 / 3 * (x1 - next_x), next_y + 2.0 / 3 * (y1 - next_y),
              next_x, next_y);
        control_x = x1;
        control_y = y1;
      } else {
        cubic(&b, x, y, x1, y1, x2, y2, next_x, next_y);
        control_x = x2;
        control_y = y2;
      }
      x = next_x;
      y = next_y;
    } else {
      double rx = number(&p);
      separator(&p);
      double ry = number(&p);
      separator(&p);
      double rotation = number(&p);
      separator(&p);
      int large = flag(&p);
      separator(&p);
      int sweep = flag(&p);
      separator(&p);
      double next_x = number(&p) + dx;
      separator(&p);
      double next_y = number(&p) + dy;
      arc(&b, x, y, rx, ry, rotation, large, sweep, next_x, next_y);
      x = next_x;
      y = next_y;
    }
    previous = upper;
    separator(&p);
  }
}

// Rebuilding an icon tree need not flatten the same curves again. Keep only
// small paths, keyed by the exact path data and the screen-space tolerance.
// Each node still owns its points and resolves paint, transforms and hit
// bounds independently. Large illustrations never enter the cache.
void svg_path_parse(SvgPath *path, const char *data, double tolerance) {
  enum { SLOTS = 32, BYTES = 192, POINTS = 96 };

  typedef struct {
    double tolerance;
    size_t count;
    char data[BYTES];
    SvgPoint points[POINTS];
  } Icon;

  static Icon icons[SLOTS];
  static unsigned next;
  size_t length = strlen(data);
  if (length >= BYTES) {
    parse(path, data, tolerance);
    return;
  }
  for (int i = 0; i < SLOTS; i++) {
    const Icon *icon = &icons[i];
    if (icon->count && icon->tolerance == tolerance && !strcmp(icon->data, data)) {
      size_t bytes = icon->count * sizeof *icon->points;
      SvgPoint *points = realloc(path->points, bytes);
      if (!points) {
        bundle_fatal("cannot allocate SVG path");
      }
      path->points = memcpy(points, icon->points, bytes);
      path->count = icon->count;
      return;
    }
  }
  parse(path, data, tolerance);
  if (path->count && path->count <= POINTS) {
    Icon *icon = &icons[next++ % SLOTS];
    icon->tolerance = tolerance;
    icon->count = path->count;
    memcpy(icon->data, data, length + 1);
    memcpy(icon->points, path->points, path->count * sizeof *path->points);
  }
}
