/* Paths live outside the drawing-state stack. Cairo retains them in device
 * coordinates, including segments built under different transformations. */
static void canvas_quad(cairo_t *cr, double x1, double y1, double x2, double y2) {
  double x, y;
  raster.get_current_point(cr, &x, &y);
  raster.curve_to(cr, (x + 2 * x1) / 3, (y + 2 * y1) / 3, (x2 + 2 * x1) / 3,
                  (y2 + 2 * y1) / 3, x2, y2);
}

static int canvas_svg_path(cairo_t *cr, const char *text) {
  int command = 0;
  double x = 0, y = 0, start_x = 0, start_y = 0;
  while (*text) {
    while (isspace((unsigned char)*text) || *text == ',') {
      text++;
    }
    if (!*text) {
      break;
    }
    if (isalpha((unsigned char)*text)) {
      command = *text++;
    }
    int op = toupper(command), relative = islower(command);
    if (op == 'Z') {
      raster.close_path(cr);
      x = start_x;
      y = start_y;
      command = 0;
      continue;
    }
    int n = op == 'C'                ? 6
            : op == 'Q'              ? 4
            : op == 'M' || op == 'L' ? 2
            : op == 'H' || op == 'V' ? 1
                                     : 0;
    if (!n) {
      return 0;
    }
    double v[6];
    for (int i = 0; i < n; i++) {
      while (isspace((unsigned char)*text) || *text == ',') {
        text++;
      }
      char *end;
      v[i] = ascii_strtod(text, &end);
      if (text == end || !isfinite(v[i])) {
        return 0;
      }
      text = end;
      if (relative) {
        v[i] += (op == 'V' || i % 2) ? y : x;
      }
    }
    if (op == 'V') {
      y = v[0];
    } else if (op == 'H') {
      x = v[0];
    } else {
      x = v[n - 2];
      y = v[n - 1];
    }
    if (op == 'M') {
      raster.move_to(cr, x, y);
      start_x = x;
      start_y = y;
      command = relative ? 'l' : 'L';
    } else if (op == 'C') {
      raster.curve_to(cr, v[0], v[1], v[2], v[3], x, y);
    } else if (op == 'Q') {
      canvas_quad(cr, v[0], v[1], x, y);
    } else {
      raster.line_to(cr, x, y);
    }
  }
  return 1;
}

static void canvas_append(cairo_t *cr, cairo_t *from) {
  cairo_path_t *path = raster.copy_path(from);
  raster.append_path(cr, path);
  raster.path_destroy(path);
}

/* DOMMatrix2DInit reads short names before the long aliases. Read and convert
 * every member once, then validate the pairs before touching either path. */
static int canvas_matrix_2d(ZxRuntime *r, ZxValue init, double out[6]) {
  static const char *const names[] = {"a",   "b",   "c",   "d",   "e",   "f",
                                      "m11", "m12", "m21", "m22", "m41", "m42"};
  if (!webidl_object(init)) {
    dom_exception(r, "TypeError", "Expected a two-dimensional transform dictionary");
  }
  double value[12] = {0};
  int given[12];
  for (int i = 0; i < 12; i++) {
    ZxValue member = field(r, init, names[i]);
    given[i] = member.type != ZX_VOID;
    if (given[i]) {
      value[i] = webidl_number(r, member).number;
    }
  }
  int finite = 1;
  for (int i = 0; i < 6; i++) {
    double x = value[i], y = value[i + 6];
    if (given[i] && given[i + 6] && x != y && !(isnan(x) && isnan(y))) {
      dom_exception(r, "TypeError", "Conflicting two-dimensional transform members");
    }
    out[i] = given[i] ? x : given[i + 6] ? y : (i == 0 || i == 3);
    if (!isfinite(out[i])) {
      finite = 0;
    }
  }
  return finite;
}

static void canvas_add_path(ZxRuntime *r, cairo_t *cr, const ZxValue *args,
                            size_t count) {
  Canvas *other = count ? zx_userdata_data(args[0], &canvas_class) : NULL;
  if (!other || other->kind != CANVAS_PATH) {
    dom_exception(r, "TypeError", "Expected a Path2D");
  }
  if (count < 2 || args[1].type == ZX_VOID || args[1].type == ZX_NULL) {
    canvas_append(cr, other->cr);
    return;
  }
  double m[6];
  if (!canvas_matrix_2d(r, args[1], m)) {
    return;
  }
  /* A singular transform is valid. Transform a snapshot of the path instead
   * of installing a non-invertible matrix on the destination context. */
  cairo_path_t *path = raster.copy_path(other->cr);
  for (int i = 0; i < path->num_data; i += path->data[i].header.length) {
    cairo_path_data_t *segment = &path->data[i];
    for (int j = 1; j < segment->header.length; j++) {
      double x = segment[j].point.x, y = segment[j].point.y;
      segment[j].point.x = m[0] * x + m[2] * y + m[4];
      segment[j].point.y = m[1] * x + m[3] * y + m[5];
    }
  }
  raster.append_path(cr, path);
  raster.path_destroy(path);
}

static void canvas_restore_path(cairo_t *cr, cairo_path_t *path) {
  if (path) {
    raster.new_path(cr);
    raster.append_path(cr, path);
    raster.path_destroy(path);
  }
}

static void canvas_source_color(cairo_t *cr, CanvasColor color, double alpha) {
  raster.set_source_rgba(cr, (color.rgb >> 16) / 255., ((color.rgb >> 8) & 255) / 255.,
                         (color.rgb & 255) / 255., color.alpha * alpha / 255.);
}

static ZxValue canvas_color_string(ZxRuntime *r, CanvasColor color) {
  char result[64];
  if (color.alpha == 255) {
    snprintf(result, sizeof result, "#%06x", color.rgb);
  } else {
    ascii_snprintf(result, sizeof result, "rgba(%u, %u, %u, %.3g)", color.rgb >> 16,
                   (color.rgb >> 8) & 255, color.rgb & 255, color.alpha / 255.);
  }
  return zx_utf8(r, result);
}

static int canvas_composite(const char *text) {
  static const struct {
    const char *name;
    cairo_operator_t op;
  } ops[] = {{"source-over", CAIRO_OPERATOR_OVER},
             {"source-in", CAIRO_OPERATOR_IN},
             {"source-out", CAIRO_OPERATOR_OUT},
             {"source-atop", CAIRO_OPERATOR_ATOP},
             {"destination-over", CAIRO_OPERATOR_DEST_OVER},
             {"destination-in", CAIRO_OPERATOR_DEST_IN},
             {"destination-out", CAIRO_OPERATOR_DEST_OUT},
             {"destination-atop", CAIRO_OPERATOR_DEST_ATOP},
             {"lighter", CAIRO_OPERATOR_ADD},
             {"copy", CAIRO_OPERATOR_SOURCE},
             {"xor", CAIRO_OPERATOR_XOR},
             {"multiply", CAIRO_OPERATOR_MULTIPLY},
             {"screen", CAIRO_OPERATOR_SCREEN},
             {"overlay", CAIRO_OPERATOR_OVERLAY},
             {"darken", CAIRO_OPERATOR_DARKEN},
             {"lighten", CAIRO_OPERATOR_LIGHTEN},
             {"color-dodge", CAIRO_OPERATOR_COLOR_DODGE},
             {"color-burn", CAIRO_OPERATOR_COLOR_BURN},
             {"hard-light", CAIRO_OPERATOR_HARD_LIGHT},
             {"soft-light", CAIRO_OPERATOR_SOFT_LIGHT},
             {"difference", CAIRO_OPERATOR_DIFFERENCE},
             {"exclusion", CAIRO_OPERATOR_EXCLUSION},
             {"hue", CAIRO_OPERATOR_HSL_HUE},
             {"saturation", CAIRO_OPERATOR_HSL_SATURATION},
             {"color", CAIRO_OPERATOR_HSL_COLOR},
             {"luminosity", CAIRO_OPERATOR_HSL_LUMINOSITY}};

  for (size_t i = 0; i < sizeof ops / sizeof *ops; i++) {
    if (!strcmp(text, ops[i].name)) {
      return ops[i].op;
    }
  }
  return -1;
}

/* Color-only filters can be applied directly to solid paint. Fragment URLs
 * resolve against the current DOM, so edited flood nodes take effect at draw. */
static CanvasColor canvas_filter(Canvas *c, CanvasColor paint) {
  const char *filter = c->state->filter;
  if (!strncmp(filter, "url(#", 5)) {
    Node *owner = zx_userdata_data(c->owner, &node_class);
    if (!owner) {
      return paint;
    }
    Node *document = tree_root(owner);
    if (document->html.type != HTML_DOCUMENT) {
      document = zx_userdata_data(c->document, &node_class);
    }
    if (!document) {
      return paint;
    }
    size_t n = strcspn(filter + 5, ")");
    for (Node *node = first(document); node; node = following(document, node)) {
      if (node->html.type != HTML_ELEMENT) {
        continue;
      }
      const char *id = attribute(node, "id");
      if (!id || strlen(id) != n || strncmp(id, filter + 5, n) ||
          strcasecmp(node->html.name, "filter")) {
        continue;
      }
      for (Node *child = first(node); child; child = next(child)) {
        if (child->html.type == HTML_ELEMENT &&
            !strcasecmp(child->html.name, "feFlood")) {
          const char *color = attribute(child, "flood-color");
          CanvasColor flood = {0, 255};
          if (color) {
            css_color(color, NULL, NULL, &flood.rgb, &flood.alpha);
          }
          flood.alpha = (unsigned)round(
              fmax(0, fmin(1, number_attr(child, "flood-opacity", 1))) * flood.alpha);
          return flood;
        }
      }
      break;
    }
  } else if (strcmp(filter, "none")) {
    const char *p = strchr(filter, '(');
    if (!p) {
      return paint;
    }
    char *end;
    double amount = ascii_strtod(p + 1, &end);
    if (end == p + 1) {
      amount = 1;
    }
    if (*end == '%') {
      amount /= 100;
    }
    if (!strncmp(filter, "opacity(", 8)) {
      paint.alpha = (unsigned)round(paint.alpha * fmin(1, amount));
    } else {
      unsigned rgb = 0;
      for (int shift = 0; shift <= 16; shift += 8) {
        double channel = (paint.rgb >> shift) & 255;
        if (!strncmp(filter, "invert(", 7)) {
          channel += (255 - 2 * channel) * fmin(1, amount);
        }
        if (!strncmp(filter, "brightness(", 11)) {
          channel *= amount;
        }
        if (!strncmp(filter, "contrast(", 9)) {
          channel = (channel - 127.5) * amount + 127.5;
        }
        rgb |= (unsigned)round(fmax(0, fmin(255, channel))) << shift;
      }
      paint.rgb = rgb;
    }
  }
  return paint;
}

#include "dom_canvas_paint.h"

/* Approximate a Gaussian with three box filters in each axis. The running
 * sum keeps the cost independent of the chosen blur radius. */
static void canvas_blur_line(const unsigned char *src, unsigned char *dst, int length,
                             int stride, int radius) {
  int sum = 0;
  for (int i = 0; i < length && i < radius; i++) {
    sum += src[(size_t)i * stride];
  }
  for (int i = 0; i < length; i++) {
    if (i + radius < length) {
      sum += src[(size_t)(i + radius) * stride];
    }
    if (i > radius) {
      sum -= src[(size_t)(i - radius - 1) * stride];
    }
    dst[(size_t)i * stride] = (unsigned char)((sum + radius) / (2 * radius + 1));
  }
}

static void canvas_soft_shadow(Canvas *c, int stroke, double alpha) {
  CanvasState *s = c->state;
  int w = c->width, h = c->height;
  if (!w || !h) {
    return;
  }
  cairo_surface_t *mask = raster.image_surface_create(CAIRO_FORMAT_A8, w, h);
  if (raster.surface_status(mask)) {
    raster.surface_destroy(mask);
    zx_error("Cannot allocate shadow mask");
  }
  cairo_t *ctx = raster.create(mask);
  cairo_matrix_t matrix;
  raster.get_matrix(c->cr, &matrix);
  matrix.x0 += s->offset_x;
  matrix.y0 += s->offset_y;
  raster.set_matrix(ctx, &matrix);
  cairo_path_t *path = raster.copy_path(c->cr);
  raster.append_path(ctx, path);
  raster.path_destroy(path);
  if (stroke) {
    raster.set_line_width(ctx, s->line_width);
    raster.set_line_cap(ctx, raster.get_line_cap(c->cr));
    raster.set_line_join(ctx, raster.get_line_join(c->cr));
    raster.set_miter_limit(ctx, s->miter);
    raster.set_dash(ctx, s->dash, (int)s->dash_count, s->dash_offset);
    raster.stroke_preserve(ctx);
  } else {
    raster.set_fill_rule(ctx, raster.get_fill_rule(c->cr));
    raster.fill_preserve(ctx);
  }
  raster.destroy(ctx);
  raster.surface_flush(mask);
  int stride = raster.image_surface_get_stride(mask);
  unsigned char *data = raster.image_surface_get_data(mask),
                *tmp = malloc((size_t)stride * h);
  if (!tmp) {
    raster.surface_destroy(mask);
    zx_error("Cannot allocate shadow buffer");
  }
  double sigma = fmin(32767, s->blur / 2);
  int lower = (int)floor((sqrt(4 * sigma * sigma + 1) - 1) / 2);
  int narrow = (int)round(3 * ((lower + 1.) * (lower + 2.) - sigma * sigma) /
                          (2 * (lower + 1.)));
  for (int pass = 0; pass < 3; pass++) {
    int radius = lower + (pass >= narrow);
    if (!radius) {
      continue;
    }
    for (int y = 0; y < h; y++) {
      canvas_blur_line(data + (size_t)y * stride, tmp + (size_t)y * stride, w, 1,
                       radius);
    }
    for (int x = 0; x < w; x++) {
      canvas_blur_line(tmp + x, data + x, h, stride, radius);
    }
  }
  free(tmp);
  raster.surface_mark_dirty(mask);
  raster.save(c->cr);
  raster.identity_matrix(c->cr);
  canvas_source_color(c->cr, s->shadow, alpha);
  raster.mask_surface(c->cr, mask, 0, 0);
  raster.restore(c->cr);
  raster.surface_destroy(mask);
}

static void canvas_paint_path(Canvas *c, int stroke, int clear) {
  cairo_t *cr = c->cr;
  CanvasState *s = c->state;
  raster.save(cr);
  if (clear) {
    raster.set_operator(cr, CAIRO_OPERATOR_CLEAR);
    raster.fill_preserve(cr);
  } else {
    CanvasColor color = canvas_filter(c, stroke ? s->stroke : s->fill);
    if (s->shadow.alpha && s->blur > 0) {
      canvas_soft_shadow(c, stroke, s->alpha * color.alpha / 255.);
    } else if (s->shadow.alpha && (s->offset_x || s->offset_y)) {
      raster.save(cr);
      raster.identity_matrix(cr);
      cairo_path_t *original = raster.copy_path(cr);
      raster.translate(cr, s->offset_x, s->offset_y);
      raster.new_path(cr);
      raster.append_path(cr, original);
      canvas_source_color(cr, s->shadow, s->alpha * color.alpha / 255.);
      if (stroke) {
        raster.stroke_preserve(cr);
      } else {
        raster.fill_preserve(cr);
      }
      raster.identity_matrix(cr);
      canvas_restore_path(cr, original);
      raster.restore(cr);
    }
    CanvasPaint *paint =
        zx_userdata_data(stroke ? s->stroke_paint : s->fill_paint, &paint_class);
    if (paint) {
      canvas_apply_paint(c, paint);
    } else {
      canvas_source_color(cr, color, s->alpha);
    }
    if (stroke) {
      raster.stroke_preserve(cr);
    } else {
      raster.fill_preserve(cr);
    }
  }
  raster.restore(cr);
}

static double canvas_font(const char *text, cairo_t *cr) {
  const char *p = text;
  while (*p && !isdigit((unsigned char)*p)) {
    p++;
  }
  char *end;
  double px = ascii_strtod(p, &end);
  if (p == end || !isfinite(px) || px <= 0 || strncmp(end, "px ", 3) || !end[3]) {
    return 0;
  }
  if (cr) {
    raster.select_font_face(
        cr, end + 3,
        strstr(text, "italic") ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
        strstr(text, "bold") ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    raster.set_font_size(cr, px);
  }
  return px;
}

/* Distance up from the alphabetic baseline to the requested anchor. The
 * em box has the requested CSS size, independent of the string's ink. */
static double canvas_baseline(const char *name, const cairo_font_extents_t *font,
                              double size) {
  if (!strcmp(name, "hanging")) {
    return font->ascent * 0.8;
  }
  if (!strcmp(name, "ideographic")) {
    return -font->descent;
  }
  double height = font->ascent + font->descent;
  if (!strcmp(name, "alphabetic") || height <= 0) {
    return 0;
  }
  double top = size * (font->ascent / height);
  if (!strcmp(name, "middle")) {
    return top - size / 2;
  }
  return !strcmp(name, "bottom") ? top - size : top;
}

/* Use the same positioned runs for measuring and building the text path.
 * Cairo's simple text API does not apply CSS spacing. */
static cairo_text_extents_t canvas_spaced_text(Canvas *c, char *text, int draw,
                                               double start) {
  cairo_text_extents_t total = {0};
  double cursor = 0, left = 0, right = 0, top = 0, bottom = 0;
  int ink = 0;
  for (char *p = text; *p;) {
    char *end = p + 1;
    while (((unsigned char)*end & 192) == 128) {
      end++;
    }
    char next = *end;
    *end = 0;
    cairo_text_extents_t e;
    raster.text_extents(c->cr, p, &e);
    if (draw) {
      raster.move_to(c->cr, start + cursor, 0);
      raster.text_path(c->cr, p);
    }
    if (e.width || e.height) {
      double x = cursor + e.x_bearing, y = e.y_bearing;
      left = ink ? fmin(left, x) : x;
      top = ink ? fmin(top, y) : y;
      right = ink ? fmax(right, x + e.width) : x + e.width;
      bottom = ink ? fmax(bottom, y + e.height) : y + e.height;
      ink = 1;
    }
    cursor += e.x_advance + c->state->letter_space;
    if (*p == ' ' || !strcmp(p, "\xc2\xa0")) {
      cursor += c->state->word_space;
    }
    *end = next;
    p = end;
  }
  total.x_advance = cursor;
  total.x_bearing = left;
  total.y_bearing = top;
  total.width = right - left;
  total.height = bottom - top;
  return total;
}

static ZxValue canvas_text(ZxRuntime *r, Canvas *c, const char *method,
                           const ZxValue *args, size_t count) {
  int measure = !strcmp(method, "measureText");
  if (count < (size_t)(measure ? 1 : 3)) {
    dom_exception(r, "TypeError", "missing text arguments");
  }
  double x = 0, y = 0, limit = INFINITY;
  if (!measure) {
    x = webidl_number(r, args[1]).number;
    y = webidl_number(r, args[2]).number;
    if (count >= 4 && args[3].type != ZX_VOID) {
      limit = webidl_number(r, args[3]).number;
    }
    if (!isfinite(x) || !isfinite(y) || !(limit > 0)) {
      return zx_void();
    }
  }
  char *text = zx_to_utf8(r, args[0]);
  cairo_t *cr = c->cr;
  double size = canvas_font(c->state->font, cr);
  cairo_font_extents_t font;
  raster.font_extents(cr, &font);
  cairo_text_extents_t ext;
  for (char *p = text; *p; p++) {
    if (strchr("\t\r\n\f", *p)) {
      *p = ' ';
    }
  }
  int spaced = c->state->letter_space || c->state->word_space;
  if (spaced) {
    ext = canvas_spaced_text(c, text, 0, 0);
  } else {
    raster.text_extents(cr, text, &ext);
  }
  Node *owner = zx_userdata_data(c->owner, &node_class);
  int rtl = !strcmp(c->state->direction, "rtl") ||
            (!strcmp(c->state->direction, "inherit") && owner && text_rtl(r, owner));
  double dx = 0;
  if (!strcmp(c->state->align, "center")) {
    dx = ext.x_advance / 2;
  } else if (token_in(rtl ? "right start" : "right end", c->state->align)) {
    dx = ext.x_advance;
  }
  double dy = canvas_baseline(c->state->baseline, &font, size);
  if (measure) {
    free(text);
    ZxValue object = zx_object(r, NULL, NULL, 0);
    canvas_prototype(r, object, "TextMetrics");
    put(r, object, "width", zx_number(ext.x_advance));
    put(r, object, "actualBoundingBoxLeft", zx_number(dx - ext.x_bearing));
    put(r, object, "actualBoundingBoxRight", zx_number(ext.x_bearing + ext.width - dx));
    put(r, object, "actualBoundingBoxAscent", zx_number(-ext.y_bearing - dy));
    put(r, object, "actualBoundingBoxDescent",
        zx_number(ext.height + ext.y_bearing + dy));
    double top = canvas_baseline("top", &font, size);
    put(r, object, "emHeightAscent", zx_number(top - dy));
    put(r, object, "emHeightDescent", zx_number(size - top + dy));
    put(r, object, "fontBoundingBoxAscent", zx_number(font.ascent - dy));
    put(r, object, "fontBoundingBoxDescent", zx_number(font.descent + dy));
    put(r, object, "alphabeticBaseline", zx_number(0.0 - dy));
    put(r, object, "hangingBaseline",
        zx_number(canvas_baseline("hanging", &font, size) - dy));
    put(r, object, "ideographicBaseline",
        zx_number(canvas_baseline("ideographic", &font, size) - dy));
    return object;
  }
  c->pending_opaque = 0;
  /* Compress around the alignment point. Keep the original transform for
   * the stroke, the paint source and the caller's current path. */
  double scale = ext.x_advance > limit ? limit / ext.x_advance : 1;
  cairo_path_t *path = raster.copy_path(cr);
  raster.new_path(cr);
  raster.save(cr);
  raster.translate(cr, x, y + dy);
  raster.scale(cr, scale, 1);
  raster.move_to(cr, -dx, 0);
  if (spaced) {
    canvas_spaced_text(c, text, 1, -dx);
  } else {
    raster.text_path(cr, text);
  }
  raster.restore(cr);
  free(text);
  canvas_paint_path(c, !strcmp(method, "strokeText"), 0);
  canvas_restore_path(cr, path);
  return zx_void();
}
