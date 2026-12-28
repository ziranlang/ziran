/* Work in the current user coordinates so a prior transform on the starting
 * point does not also transform the tangent radius. */
static void canvas_arc_to(ZxRuntime *r, cairo_t *cr, double x, double y, double end_x,
                          double end_y, double radius) {
  if (radius < 0) {
    dom_exception(r, "IndexSizeError", "negative arc radius");
  }
  if (!raster.has_current_point(cr)) {
    raster.move_to(cr, x, y);
    return;
  }
  double start_x, start_y;
  raster.get_current_point(cr, &start_x, &start_y);
  double ux = x - start_x, uy = y - start_y, vx = end_x - x, vy = end_y - y;
  double a = hypot(ux, uy), b = hypot(vx, vy);
  if (!radius || !a || !b || ux * vy == uy * vx) {
    raster.line_to(cr, x, y);
    return;
  }
  ux /= a;
  uy /= a;
  vx /= b;
  vy /= b;
  double cross = ux * vy - uy * vx, dot = ux * vx + uy * vy;
  if (!cross) {
    raster.line_to(cr, x, y);
    return;
  }
  /* Use the stable half-angle identity on each side of a right turn. */
  double tangent =
      radius * (dot > 0 ? fabs(cross) / (1 + dot) : (1 - dot) / fabs(cross));
  double side = copysign(1, cross);
  double cx = x - tangent * ux - side * radius * uy;
  double cy = y - tangent * uy + side * radius * ux;
  if (isfinite(cx) && isfinite(cy)) {
    (cross > 0 ? raster.arc : raster.arc_negative)(
        cr, cx, cy, radius, atan2(-side * ux, side * uy), atan2(-side * vx, side * vy));
  }
}

typedef struct {
  double x, y;
} CanvasRadius;

static CanvasRadius canvas_radius(ZxRuntime *r, ZxValue value) {
  if (webidl_object(value)) {
    ZxValue x = field(r, value, "x");
    double rx = x.type == ZX_VOID ? 0 : webidl_number(r, x).number;
    ZxValue y = field(r, value, "y");
    return (CanvasRadius){rx, y.type == ZX_VOID ? 0 : webidl_number(r, y).number};
  }
  double radius = webidl_number(r, value).number;
  return (CanvasRadius){radius, radius};
}

static int canvas_radii(ZxRuntime *r, ZxValue value, CanvasRadius radii[4]) {
  if (value.type != ZX_ARRAY && webidl_object(value) &&
      zx_get(r, value, well_known(r, "iterator")).type == ZX_FUNCTION) {
    value = zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), &value, 1);
  }
  size_t n = value.type == ZX_ARRAY ? value.heap->length : 1;
  if (n < 1 || n > 4) {
    dom_exception(r, "RangeError", "roundRect requires one to four radii");
  }
  for (size_t i = 0; i < n; i++) {
    CanvasRadius radius = canvas_radius(
        r, value.type == ZX_ARRAY ? zx_get(r, value, zx_number(i)) : value);
    if (!isfinite(radius.x) || !isfinite(radius.y)) {
      return 0;
    }
    if (radius.x < 0 || radius.y < 0) {
      dom_exception(r, "RangeError", "negative corner radius");
    }
    radii[i] = radius;
  }
  if (n == 1) {
    radii[1] = radii[0];
  }
  if (n <= 2) {
    radii[2] = radii[0];
  }
  if (n <= 3) {
    radii[3] = radii[1];
  }
  return 1;
}

static void canvas_corner(cairo_t *cr, double x, double y, CanvasRadius radius,
                          int quadrant) {
  if (!radius.x || !radius.y) {
    raster.line_to(cr, x, y);
    return;
  }
  double quarter = 1.5707963267948966;
  raster.save(cr);
  raster.translate(cr, x + (quadrant == 0 || quadrant == 3 ? radius.x : -radius.x),
                   y + (quadrant < 2 ? radius.y : -radius.y));
  raster.scale(cr, radius.x, radius.y);
  raster.arc(cr, 0, 0, 1, (quadrant - 2) * quarter, (quadrant - 1) * quarter);
  raster.restore(cr);
}

static void canvas_round_rect(cairo_t *cr, double x, double y, double w, double h,
                              CanvasRadius radii[4]) {
  /* A common scale keeps all four elliptical corners in proportion. Reflect
   * the coordinate system for signed dimensions to preserve winding. */
  double width = fabs(w), height = fabs(h);
  double horizontal = fmax(radii[0].x + radii[1].x, radii[2].x + radii[3].x);
  double vertical = fmax(radii[0].y + radii[3].y, radii[1].y + radii[2].y);
  double scale = fmin(horizontal > width ? width / horizontal : 1,
                      vertical > height ? height / vertical : 1);
  for (int i = 0; i < 4; i++) {
    radii[i].x *= scale;
    radii[i].y *= scale;
  }
  raster.save(cr);
  raster.translate(cr, x, y);
  raster.scale(cr, w < 0 ? -1 : 1, h < 0 ? -1 : 1);
  raster.move_to(cr, radii[0].x, 0);
  canvas_corner(cr, width, 0, radii[1], 1);
  canvas_corner(cr, width, height, radii[2], 2);
  canvas_corner(cr, 0, height, radii[3], 3);
  canvas_corner(cr, 0, 0, radii[0], 0);
  raster.close_path(cr);
  raster.restore(cr);
  raster.move_to(cr, x, y);
}

static void canvas_path_corner(ZxRuntime *r, Canvas *canvas, int arc,
                               const ZxValue *args, size_t count) {
  size_t required = arc ? 5 : 4;
  if (count < required) {
    dom_exception(r, "TypeError", "missing path coordinates");
  }
  double v[5];
  for (size_t i = 0; i < required; i++) {
    v[i] = webidl_number(r, args[i]).number;
  }
  for (size_t i = 0; i < required; i++) {
    if (!isfinite(v[i])) {
      return;
    }
  }
  /* Argument conversion can resize the canvas, replacing its Cairo context. */
  if (arc) {
    canvas_arc_to(r, canvas->cr, v[0], v[1], v[2], v[3], v[4]);
  } else {
    CanvasRadius radii[4] = {0};
    if (count <= 4 || args[4].type == ZX_VOID || canvas_radii(r, args[4], radii)) {
      canvas_round_rect(canvas->cr, v[0], v[1], v[2], v[3], radii);
    }
  }
}
