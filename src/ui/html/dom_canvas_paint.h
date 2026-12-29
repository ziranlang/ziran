/* Paint servers are shared by saved drawing states. A pattern captures pixels
 * at creation, whereas gradients keep accepting stops after assignment. */
typedef struct {
  double offset;
  CanvasColor color;
} CanvasStop;

enum { PAINT_LINEAR, PAINT_RADIAL, PAINT_CONIC, PAINT_TILE };

typedef struct {
  int kind, width, height, repeat_x, repeat_y;
  double v[6];
  CanvasStop *stops;
  size_t count;
  cairo_surface_t *tile;
} CanvasPaint;

static void canvas_free_paint(void *data) {
  CanvasPaint *p = data;
  if (p->tile) {
    raster.surface_destroy(p->tile);
  }
  free(p->stops);
  free(p);
}

static const ZxClass paint_class = {"CanvasPaint", canvas_free_paint, NULL};

static ZxValue canvas_edit_paint(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  CanvasPaint *p = zx_userdata_data(fn.heap->items[0], &paint_class);
  if (p->kind == PAINT_TILE) {
    double m[6] = {1, 0, 0, 1, 0, 0};
    if (!count || args[0].type == ZX_VOID || args[0].type == ZX_NULL ||
        canvas_matrix_2d(r, args[0], m)) {
      memcpy(p->v, m, sizeof m);
    }
    return zx_void();
  }
  if (count < 2) {
    dom_exception(r, "TypeError", "Expected offset and color");
  }
  double offset = webidl_number(r, args[0]).number;
  if (!isfinite(offset)) {
    dom_exception(r, "TypeError", "Nonfinite color stop");
  }
  if (offset < 0 || offset > 1) {
    dom_exception(r, "IndexSizeError", "Color stop outside gradient");
  }
  char *css = zx_to_utf8(r, args[1]);
  CanvasColor color;
  int ok = css_color(css, NULL, NULL, &color.rgb, &color.alpha);
  free(css);
  if (!ok) {
    throw_dom_exception(r, "SyntaxError", "Invalid color stop");
  }
  CanvasStop *stops = realloc(p->stops, (p->count + 1) * sizeof *stops);
  if (!stops) {
    zx_error("out of memory");
  }
  p->stops = stops;
  size_t i = p->count++;
  while (i && stops[i - 1].offset > offset) {
    stops[i] = stops[i - 1];
    i--;
  }
  stops[i] = (CanvasStop){offset, color};
  return zx_void();
}

static ZxValue canvas_paint_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t count) {
  (void)fn;
  CanvasPaint *p = zx_userdata_data(args[0], &paint_class);
  char key[64];
  member_name(args[1], key);
  return count == 2 &&
                 !strcmp(key, p->kind == PAINT_TILE ? "setTransform" : "addColorStop")
             ? zx_native_closure(r, canvas_edit_paint, args, 1)
             : zx_void();
}

static ZxValue canvas_create_paint(ZxRuntime *r, const char *name, const ZxValue *args,
                                   size_t count) {
  int kind = !strcmp(name, "createPattern")          ? PAINT_TILE
             : !strcmp(name, "createLinearGradient") ? PAINT_LINEAR
             : !strcmp(name, "createRadialGradient") ? PAINT_RADIAL
                                                     : PAINT_CONIC;
  size_t n = kind == PAINT_TILE     ? 2
             : kind == PAINT_LINEAR ? 4
             : kind == PAINT_RADIAL ? 6
                                    : 3;
  if (count < n) {
    dom_exception(r, "TypeError", "Missing canvas paint arguments");
  }
  double v[6] = {1, 0, 0, 1, 0, 0};
  int rx = 0, ry = 0;
  Canvas *source = NULL;
  if (kind == PAINT_TILE) {
    char *mode = args[1].type == ZX_NULL ? strdup("") : zx_to_utf8(r, args[1]);
    int both = !*mode || !strcmp(mode, "repeat");
    rx = both || !strcmp(mode, "repeat-x");
    ry = both || !strcmp(mode, "repeat-y");
    int ok = rx || ry || !strcmp(mode, "no-repeat");
    free(mode);
    if (!ok) {
      throw_dom_exception(r, "SyntaxError", "Invalid repetition");
    }
    source = canvas_source(r, args[0]);
    if (!source) {
      return zx_null();
    }
    if (!source->width || !source->height) {
      dom_exception(r, "InvalidStateError", "Empty pattern source");
    }
  } else {
    for (size_t i = 0; i < n; i++) {
      v[i] = webidl_number(r, args[i]).number;
      if (!isfinite(v[i])) {
        dom_exception(r, "TypeError", "Nonfinite gradient coordinate");
      }
    }
    if (kind == PAINT_RADIAL && (v[2] < 0 || v[5] < 0)) {
      dom_exception(r, "IndexSizeError", "Negative radius");
    }
  }
  CanvasPaint *p = calloc(1, sizeof *p);
  if (!p) {
    zx_error("out of memory");
  }
  p->kind = kind;
  memcpy(p->v, v, sizeof v);
  if (source) {
    p->repeat_x = rx;
    p->repeat_y = ry;
    p->width = source->width;
    p->height = source->height;
    p->tile = raster.image_surface_create(source->floating ? CAIRO_FORMAT_RGBA128F
                                                           : CAIRO_FORMAT_ARGB32,
                                          p->width, p->height);
    cairo_t *copy = raster.create(p->tile);
    raster.set_source_surface(copy, source->surface, 0, 0);
    raster.paint(copy);
    raster.destroy(copy);
  }
  ZxValue result = zx_userdata(r, &paint_class, p,
                               zx_native_closure(r, canvas_paint_access, NULL, 0));
  canvas_prototype(r, result, source ? "CanvasPattern" : "CanvasGradient");
  return result;
}

static unsigned canvas_conic_pixel(CanvasPaint *p, double x, double y, double alpha) {
  double t = (atan2(y - p->v[2], x - p->v[1]) - p->v[0]) / (2 * M_PI);
  t -= floor(t);
  size_t lo = 0, hi = p->count;
  while (lo < hi) {
    size_t i = lo + (hi - lo) / 2;
    if (p->stops[i].offset <= t) {
      lo = i + 1;
    } else {
      hi = i;
    }
  }
  CanvasStop a = p->stops[lo ? lo - 1 : 0],
             b = p->stops[lo < p->count ? lo : p->count - 1];
  double f = a.offset == b.offset ? 0 : (t - a.offset) / (b.offset - a.offset);
  double opacity = (a.color.alpha * (1 - f) + b.color.alpha * f) * alpha / 255.;
  unsigned pixel = (unsigned)round(opacity * 255) << 24;
  for (int shift = 0; shift < 24; shift += 8) {
    double channel =
        ((a.color.rgb >> shift) & 255) * (1 - f) + ((b.color.rgb >> shift) & 255) * f;
    pixel |= (unsigned)round(channel * opacity) << shift;
  }
  return pixel;
}

static void canvas_apply_paint(Canvas *c, CanvasPaint *p) {
  cairo_t *cr = c->cr;
  double *v = p->v, alpha = c->state->alpha;
  if (p->kind != PAINT_TILE &&
      (!p->count || (p->kind == PAINT_LINEAR && v[0] == v[2] && v[1] == v[3]) ||
       (p->kind == PAINT_RADIAL && v[0] == v[3] && v[1] == v[4] && v[2] == v[5]))) {
    raster.set_source_rgba(cr, 0, 0, 0, 0);
    return;
  }
  if (p->kind == PAINT_LINEAR || p->kind == PAINT_RADIAL) {
    cairo_pattern_t *g =
        p->kind == PAINT_LINEAR
            ? raster.pattern_create_linear(v[0], v[1], v[2], v[3])
            : raster.pattern_create_radial(v[0], v[1], v[2], v[3], v[4], v[5]);
    for (size_t i = 0; i < p->count; i++) {
      CanvasColor color = canvas_filter(c, p->stops[i].color);
      raster.pattern_add_color_stop_rgba(
          g, p->stops[i].offset, (color.rgb >> 16) / 255.,
          ((color.rgb >> 8) & 255) / 255., (color.rgb & 255) / 255.,
          alpha * color.alpha / 255.);
    }
    raster.pattern_set_extend(g, CAIRO_EXTEND_PAD);
    raster.set_source(cr, g);
    raster.pattern_destroy(g);
    return;
  }
  cairo_matrix_t m;
  raster.get_matrix(cr, &m);
  cairo_surface_t *image =
      raster.image_surface_create(CAIRO_FORMAT_ARGB32, c->width, c->height);
  if (raster.surface_status(image)) {
    raster.surface_destroy(image);
    zx_error("Cannot allocate canvas paint");
  }
  if (p->kind == PAINT_TILE) {
    cairo_t *copy = raster.create(image);
    raster.set_matrix(copy, &m);
    cairo_matrix_t tile = {v[0], v[1], v[2], v[3], v[4], v[5]};
    if (v[0] * v[3] != v[1] * v[2]) {
      raster.transform(copy, &tile);
      double x1, y1, x2, y2;
      raster.clip_extents(copy, &x1, &y1, &x2, &y2);
      raster.rectangle(copy, p->repeat_x ? x1 : 0, p->repeat_y ? y1 : 0,
                       p->repeat_x ? x2 - x1 : p->width,
                       p->repeat_y ? y2 - y1 : p->height);
      raster.clip(copy);
      raster.set_source_surface(copy, p->tile, 0, 0);
      raster.pattern_set_extend(raster.get_source(copy), CAIRO_EXTEND_REPEAT);
      raster.pattern_set_filter(raster.get_source(copy), c->state->smooth
                                                             ? CAIRO_FILTER_BILINEAR
                                                             : CAIRO_FILTER_NEAREST);
      raster.paint_with_alpha(copy, alpha);
    }
    raster.destroy(copy);
  } else {
    unsigned char *bytes = raster.image_surface_get_data(image);
    int stride = raster.image_surface_get_stride(image);
    for (int y = 0; y < c->height; y++) {
      uint32_t *row = (uint32_t *)(bytes + (size_t)y * stride);
      for (int x = 0; x < c->width; x++) {
        double u = x + .5, w = y + .5;
        raster.device_to_user(cr, &u, &w);
        row[x] = canvas_conic_pixel(p, u, w, alpha);
      }
    }
    raster.surface_mark_dirty(image);
  }
  raster.identity_matrix(cr);
  raster.set_source_surface(cr, image, 0, 0);
  raster.set_matrix(cr, &m);
  raster.surface_destroy(image);
}
