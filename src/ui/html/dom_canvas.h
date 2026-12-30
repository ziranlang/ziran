#include "zx/numeric_views.h"
#include "dom_webgl_device.h"

typedef struct {
  unsigned rgb, alpha;
} CanvasColor;

typedef struct CanvasState {
  struct CanvasState *previous;
  ZxValue fill_paint, stroke_paint, lang;
  double letter_space, word_space, blur;
  CanvasColor fill, stroke, shadow;
  double alpha, line_width, miter, offset_x, offset_y, dash_offset;
  double *dash;
  size_t dash_count;
  int smooth;
  char direction[8], quality[8], kerning[8], stretch[20], caps[20], rendering[24];
  char composite[32], align[12], baseline[16], cap[8], join[8], font[128], filter[256];
} CanvasState;

enum { CANVAS_ELEMENT, CANVAS_OFFSCREEN, CANVAS_BITMAP, CANVAS_PATH };

enum {
  CANVAS_UNBOUND,
  CANVAS_2D,
  CANVAS_RENDERER,
  CANVAS_WEBGL,
  CANVAS_WEBGL2,
  CANVAS_WEBGPU
};

typedef struct {
  ZxValue owner, context, document, players, offscreen;
  int width, height, kind, mode, opaque, closed;
  /* An opaque element reads as transparent until its 2D backing store is used.
   * Cairo allocates eagerly, so track the browser-visible state separately. */
  int desynchronized, wide_gamut;
  int pending_opaque, frequent_reads, extended_range, floating;
  /* The size that was asked for. A larger one than the host can back loses the
   * 2D context until it changes, unless a listener declined the restoration. */
  int asked_width, asked_height, lost, abandoned;
  cairo_surface_t *surface;
  cairo_t *cr;
  CanvasState *state;
  WebGLDevice *gl;
} Canvas;

static void canvas_trace(void *data, void (*mark)(ZxValue)) {
  Canvas *c = data;
  mark(c->owner);
  mark(c->document);
  mark(c->context);
  mark(c->players);
  mark(c->offscreen);
  for (CanvasState *s = c->state; s; s = s->previous) {
    mark(s->lang);
    mark(s->fill_paint);
    mark(s->stroke_paint);
  }
}

static void canvas_pop(Canvas *c) {
  CanvasState *old = c->state;
  c->state = old->previous;
  free(old->dash);
  free(old);
}

static void canvas_dispose(Canvas *c) {
  while (c->state) {
    canvas_pop(c);
  }
  if (c->cr) {
    raster.destroy(c->cr);
    c->cr = NULL;
  }
  if (c->surface) {
    raster.surface_destroy(c->surface);
    c->surface = NULL;
  }
}

static void canvas_free(void *data) {
  webgl_destroy(((Canvas *)data)->gl);
  canvas_dispose(data);
  free(data);
}

static const ZxClass canvas_class = {"Canvas", canvas_free, canvas_trace};
static const ZxClass context_class = {"CanvasRenderingContext2D", NULL, NULL};
static ZxValue canvas_access(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue context_access(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue canvas_method(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static int canvas_integer(double n) {
  return isfinite(n) ? (int)fmax(-INT_MAX, fmin(INT_MAX, n)) : 0;
}

static void canvas_dimensions(ZxRuntime *r, int w, int h) {
  if (w < 0 || h < 0 || w > 32767 || h > 32767 || (size_t)w * h > 67108864) {
    dom_exception(r, "IndexSizeError", "bitmap dimensions out of range");
  }
}

static void canvas_changed(ZxRuntime *, Canvas *, ZxValue);

static int canvas_fits(int w, int h) {
  return w >= 0 && h >= 0 && w <= 32767 && h <= 32767 && (size_t)w * h <= 67108864;
}

static ZxValue canvas_context_event(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  (void)args;
  (void)count;
  Canvas *c = zx_userdata_data(fn.heap->items[0], &canvas_class);
  if (zx_truth(fn.heap->items[1])) {
    ZxValue event = new_event(r, "Event", "contextlost");
    set_part(r, event, "cancelable", zx_boolean(1));
    c->abandoned = !dispatch_event(r, c->owner, event);
  }
  if (c->lost && !c->abandoned && canvas_fits(c->asked_width, c->asked_height)) {
    c->lost = 0;
    dispatch_event(r, c->owner, new_event(r, "Event", "contextrestored"));
  }
  return zx_void();
}

static void canvas_check_backing(ZxRuntime *r, Canvas *c, ZxValue surface) {
  int fits = canvas_fits(c->asked_width, c->asked_height);
  if (c->mode != CANVAS_2D || fits != c->lost || (fits && c->abandoned)) {
    return;
  }
  c->lost = 1;
  ZxValue pair[] = {surface, zx_boolean(!fits)};
  queue_task(r, zx_native_closure(r, canvas_context_event, pair, 2),
             zx_array(r, NULL, 0), 0, 0, 0);
}

static void canvas_resize(ZxRuntime *r, Canvas *c, int w, int h) {
  int grows = !c->gl && (c->kind == CANVAS_ELEMENT || c->kind == CANVAS_OFFSCREEN);
  if (!grows || w < 0 || h < 0) {
    canvas_dimensions(r, w, h);
  }
  c->asked_width = w;
  c->asked_height = h;
  if (!canvas_fits(w, h)) {
    w = h = 0;
  }
  if (w != c->width || h != c->height) {
    c->pending_opaque = c->opaque && c->kind == CANVAS_ELEMENT && c->mode == CANVAS_2D;
  }
  if (c->gl) {
    webgl_resize(c->gl, w, h);
  }
  canvas_dispose(c);
  c->width = w;
  c->height = h;
  c->surface = raster.image_surface_create(
      c->floating ? (c->opaque ? CAIRO_FORMAT_RGB96F : CAIRO_FORMAT_RGBA128F)
      : c->opaque ? CAIRO_FORMAT_RGB24
                  : CAIRO_FORMAT_ARGB32,
      w, h);
  c->cr = raster.create(c->surface);
  if (raster.surface_status(c->surface) || raster.status(c->cr)) {
    zx_error("cannot allocate canvas bitmap");
  }
  CanvasState *s = c->state = calloc(1, sizeof *s);
  if (!s) {
    zx_error("cannot allocate canvas state");
  }
  s->fill.alpha = s->stroke.alpha = 255;
  s->alpha = s->line_width = s->smooth = 1;
  s->miter = 10;
  raster.set_line_width(c->cr, 1);
  strcpy(s->direction, "inherit");
  strcpy(s->quality, "low");
  strcpy(s->kerning, "auto");
  strcpy(s->stretch, "normal");
  strcpy(s->caps, "normal");
  strcpy(s->rendering, "auto");
  strcpy(s->align, "start");
  strcpy(s->baseline, "alphabetic");
  strcpy(s->font, "10px sans-serif");
  strcpy(s->composite, "source-over");
  strcpy(s->filter, "none");
  strcpy(s->cap, "butt");
  strcpy(s->join, "miter");
  canvas_changed(r, c, zx_void());
}

/* Contexts, bitmaps and measurements come from host methods, without
 * going through the constructor call that normally installs a prototype. */
static void canvas_prototype(ZxRuntime *r, ZxValue object, const char *name) {
  ZxValue fields = class_fields(r);
  if (fields.type == ZX_OBJECT) {
    link_parent(r, object, class_prototype(r, fields, name));
  }
}

static int is_offscreen_canvas(ZxValue target) {
  Canvas *canvas = zx_userdata_data(target, &canvas_class);
  return canvas && canvas->kind == CANVAS_OFFSCREEN;
}

/* Keep the creating document until lazy allocation replaces it with the
 * surface. A detached canvas made by an iframe need not enter its DOM. */
static void canvas_origin(Node *node, Node *doc) {
  if (element_in(node, "canvas")) {
    node->canvas = doc->self;
  }
}

static ZxValue canvas_document(ZxRuntime *r, Node *node) {
  Canvas *c = zx_userdata_data(node->canvas, &canvas_class);
  if (c) {
    return c->document;
  }
  if (zx_userdata_data(node->canvas, &node_class)) {
    return node->canvas;
  }
  Node *root = tree_root(node);
  return root->html.type == HTML_DOCUMENT ? root->self : host_state(r).heap->items[0];
}

static ZxValue canvas_new(ZxRuntime *r, int kind, Node *owner, int w, int h) {
  dom_raster_backend();
  Canvas *c = calloc(1, sizeof *c);
  if (!c) {
    zx_error("cannot allocate canvas");
  }
  c->kind = kind;
  /* Like MessagePort, an offscreen canvas keeps its listener store in the
   * second capture. A resize must not replace it with the drawing state. */
  ZxValue kept[] = {zx_void(), zx_void()};
  if (kind == CANVAS_OFFSCREEN) {
    kept[1] = target_object(r, "OffscreenCanvas");
  }
  ZxValue access =
      zx_native_closure(r, canvas_access, kept, kind == CANVAS_OFFSCREEN ? 2 : 0);
  ZxValue result = zx_userdata(r, &canvas_class, c, access);
  if (kind == CANVAS_BITMAP) {
    canvas_prototype(r, result, "ImageBitmap");
  }
  c->owner = owner ? owner->self : result;
  c->document = owner ? canvas_document(r, owner) : host_state(r).heap->items[0];
  canvas_resize(r, c, w, h);
  return result;
}

static int canvas_attribute(Node *node, const char *name, int initial) {
  double n = number_attr(node, name, initial);
  return n < 0 ? initial : canvas_integer(n);
}

static void pdf_draw(Node *, Canvas *);

static ZxValue canvas_element(ZxRuntime *r, Node *node) {
  if (!zx_userdata_data(node->canvas, &canvas_class)) {
    node->canvas =
        canvas_new(r, CANVAS_ELEMENT, node, canvas_attribute(node, "width", 300),
                   canvas_attribute(node, "height", 150));
    pdf_draw(node, zx_userdata_data(node->canvas, &canvas_class));
  }
  return node->canvas;
}

static void canvas_attribute_changed(ZxRuntime *r, Node *node) {
  Canvas *c = zx_userdata_data(node->canvas, &canvas_class);
  if (c && c->offscreen.type != ZX_USERDATA) {
    canvas_resize(r, c, canvas_attribute(node, "width", 300),
                  canvas_attribute(node, "height", 150));
    canvas_check_backing(r, c, node->canvas);
  }
}

static ZxValue image_bitmap(ZxRuntime *, Node *);
static ZxValue video_frame_picture(ZxRuntime *, ZxValue);

#include "dom_webgl_context.h"

static Canvas *canvas_source(ZxRuntime *r, ZxValue value) {
  Node *node = zx_userdata_data(value, &node_class);
  if (element_in(node, "canvas")) {
    value = canvas_element(r, node);
  } else if (element_in(node, "img")) {
    value = image_bitmap(r, node);
  } else if (element_in(node, "video") && node->media.type == ZX_OBJECT) {
    value = field(r, node->media, "frame");
  } else if (!node && !zx_userdata_data(value, &canvas_class)) {
    value = video_frame_picture(r, value);
  }
  Canvas *c = zx_userdata_data(value, &canvas_class);
  if (c && c->offscreen.type == ZX_USERDATA) {
    c = zx_userdata_data(c->offscreen, &canvas_class);
  }
  if (c && !c->closed) {
    webgl_snapshot(r, c);
  }
  return c && c->kind != CANVAS_PATH && !c->closed ? c : NULL;
}

static ZxValue canvas_bound(ZxRuntime *r, ZxValue surface, ZxValue key) {
  ZxValue captures[] = {surface, key};
  return zx_native_closure(r, canvas_method, captures, 2);
}

static ZxValue canvas_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  Canvas *c = zx_userdata_data(args[0], &canvas_class);
  char name[64];
  member_name(args[1], name);
  if (c->kind == CANVAS_OFFSCREEN) {
    if (token_in("oncontextlost oncontextrestored", name)) {
      ZxValue store = fn.heap->items[1];
      if (count == 3) {
        ZxValue value = handler_value(args[2]);
        zx_set(r, store, args[1], value);
        place_handler(r, hidden_state(r, store), zx_utf8(r, name + 2),
                      value.type != ZX_NULL, 0);
      }
      return handler_value(zx_get(r, store, args[1]));
    }
    if (count == 2 &&
        token_in("addEventListener removeEventListener dispatchEvent", name)) {
      return listener_method(r, args[0], name);
    }
  }
  if (c->kind != CANVAS_PATH && token_in("width height", name)) {
    int width = !strcmp(name, "width");
    if (count == 3 && c->kind != CANVAS_BITMAP) {
      int n = canvas_integer(zx_check_number(args, count, 2, name));
      canvas_resize(r, c, width ? n : c->asked_width, width ? c->asked_height : n);
      canvas_check_backing(r, c, args[0]);
    }
    int asked = c->kind == CANVAS_OFFSCREEN;
    return zx_number(width ? (asked ? c->asked_width : c->width)
                           : (asked ? c->asked_height : c->height));
  }
  if (count == 2 &&
      ((c->kind == CANVAS_PATH &&
        token_in("moveTo lineTo rect closePath quadraticCurveTo "
                 "bezierCurveTo arc arcTo ellipse roundRect addPath",
                 name)) ||
       (c->kind == CANVAS_BITMAP && !strcmp(name, "close")) ||
       (c->kind == CANVAS_OFFSCREEN &&
        token_in("getContext transferToImageBitmap convertToBlob", name)))) {
    return canvas_bound(r, args[0], args[1]);
  }
  return zx_void();
}

static ZxValue canvas_node_read(ZxRuntime *r, Node *node, const char *name,
                                ZxValue key) {
  if (!strcmp(name, "width")) {
    return zx_number(canvas_attribute(node, name, 300));
  }
  if (!strcmp(name, "height")) {
    return zx_number(canvas_attribute(node, name, 150));
  }
  return canvas_bound(r, canvas_element(r, node), key);
}

#include "dom_canvas_pixels.h"
#include "dom_canvas_draw.h"
#include "dom_canvas_corners.h"

static ZxValue context_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  ZxValue surface = fn.heap->items[0];
  Canvas *c = zx_userdata_data(surface, &canvas_class);
  CanvasState *s = c->state;
  char name[64];
  member_name(args[1], name);
  int set = count == 3;
  ZxValue input = set ? args[2] : zx_void();
  if (!strcmp(name, "canvas")) {
    return c->owner;
  }
  if (c->mode == CANVAS_RENDERER) {
    return !strcmp(name, "transferFromImageBitmap") ? canvas_bound(r, surface, args[1])
                                                    : zx_void();
  }
  if (token_in("fillStyle strokeStyle shadowColor", name)) {
    int fill = !strcmp(name, "fillStyle"), shadow = !strcmp(name, "shadowColor");
    int server = !shadow && zx_userdata_data(input, &paint_class) != NULL;
    char *text = set && !server ? zx_to_utf8(r, input) : NULL;
    s = c->state;
    CanvasColor *color = shadow ? &s->shadow : fill ? &s->fill : &s->stroke;
    ZxValue *paint = shadow ? NULL : fill ? &s->fill_paint : &s->stroke_paint;
    if (server) {
      *paint = input;
    }
    if (text) {
      CanvasColor parsed;
      if (css_color(text, NULL, NULL, &parsed.rgb, &parsed.alpha)) {
        *color = parsed;
        if (paint) {
          *paint = zx_void();
        }
      }
      free(text);
    }
    return paint && paint->type == ZX_USERDATA ? *paint
                                               : canvas_color_string(r, *color);
  }
  if (!strcmp(name, "lang")) {
    if (set) {
      ZxValue language = zx_text(r, input);
      c->state->lang = language;
    }
    return c->state->lang.type == ZX_STRING ? c->state->lang : zx_utf8(r, "inherit");
  }
  if (token_in("letterSpacing wordSpacing", name)) {
    char *text = set ? zx_to_utf8(r, input) : NULL;
    s = c->state;
    double *slot = *name == 'l' ? &s->letter_space : &s->word_space;
    if (text) {
      double size = canvas_font(s->font, c->cr);
      CssNumericContext context = {.em = size, .rem = 16, .lh = size * 1.125};
      CssNumeric length;
      if (css_numeric_read(text, &context, &length) && length.unit == CSS_NUM_PX &&
          isfinite(length.value)) {
        *slot = length.value;
      }
      free(text);
    }
    char value[64];
    ascii_snprintf(value, sizeof value, "%.12gpx", *slot);
    return zx_utf8(r, value);
  }
  if (!strcmp(name, "shadowBlur")) {
    if (set) {
      double value = webidl_number(r, input).number;
      if (value >= 0 && isfinite(value)) {
        c->state->blur = value;
      }
    }
    return zx_number(c->state->blur);
  }
  if (!strcmp(name, "imageSmoothingEnabled")) {
    if (set) {
      s->smooth = zx_truth(input);
    }
    return zx_boolean(s->smooth);
  }
  double *number = !strcmp(name, "globalAlpha")      ? &s->alpha
                   : !strcmp(name, "lineWidth")      ? &s->line_width
                   : !strcmp(name, "miterLimit")     ? &s->miter
                   : !strcmp(name, "shadowOffsetX")  ? &s->offset_x
                   : !strcmp(name, "shadowOffsetY")  ? &s->offset_y
                   : !strcmp(name, "lineDashOffset") ? &s->dash_offset
                                                     : NULL;
  if (number) {
    if (set && input.type == ZX_NUMBER && isfinite(input.number)) {
      double n = input.number;
      if (number == &s->alpha) {
        if (n >= 0 && n <= 1) {
          *number = n;
        }
      } else if (number == &s->line_width || number == &s->miter) {
        if (n > 0) {
          *number = n;
          if (number == &s->line_width) {
            raster.set_line_width(c->cr, n);
          } else {
            raster.set_miter_limit(c->cr, n);
          }
        }
      } else {
        *number = n;
        if (number == &s->dash_offset) {
          raster.set_dash(c->cr, s->dash, (int)s->dash_count, n);
        }
      }
    }
    return zx_number(*number);
  }

  // Enum setters ignore unknown values. Keep the selected values on the
  // drawing state so save/restore and a surface reset affect them together.
  const struct {
    const char *name, *values;
    char *slot;
  } enums[] = {{"direction", "inherit ltr rtl", s->direction},
               {"imageSmoothingQuality", "low medium high", s->quality},
               {"fontKerning", "auto normal none", s->kerning},
               {"fontStretch",
                "ultra-condensed extra-condensed condensed semi-condensed normal "
                "semi-expanded expanded extra-expanded ultra-expanded",
                s->stretch},
               {"fontVariantCaps",
                "normal small-caps all-small-caps petite-caps all-petite-caps unicase "
                "titling-caps",
                s->caps},
               {"textRendering",
                "auto optimizeSpeed optimizeLegibility geometricPrecision",
                s->rendering}};

  for (size_t i = 0; i < sizeof enums / sizeof *enums; ++i) {
    if (strcmp(name, enums[i].name)) {
      continue;
    }
    if (set) {
      char *text = zx_to_utf8(r, input);
      if (token_in(enums[i].values, text)) {
        strcpy(enums[i].slot, text);
      }
      free(text);
    }
    return zx_utf8(r, enums[i].slot);
  }
  if (token_in("textAlign textBaseline font filter lineCap lineJoin "
               "globalCompositeOperation",
               name)) {
    char *dest = !strcmp(name, "textAlign")      ? s->align
                 : !strcmp(name, "textBaseline") ? s->baseline
                 : !strcmp(name, "font")         ? s->font
                 : !strcmp(name, "filter")       ? s->filter
                 : !strcmp(name, "lineCap")      ? s->cap
                 : !strcmp(name, "lineJoin")     ? s->join
                                                 : s->composite;
    if (set) {
      char *text = zx_to_utf8(r, input);
      int valid = 0;
      if (dest == s->align) {
        valid = token_in("start end left right center", text);
      }
      if (dest == s->baseline) {
        valid = token_in("top hanging middle alphabetic ideographic bottom", text);
      }
      if (dest == s->font) {
        valid = strlen(text) < sizeof s->font && canvas_font(text, NULL);
      }
      if (dest == s->filter) {
        valid =
            strlen(text) < sizeof s->filter &&
            css_value_matches(text, "none|invert(<factor>?)|opacity(<factor>?)|"
                                    "brightness(<factor>?)|contrast(<factor>?)|<url>");
      }
      if (dest == s->composite) {
        int op = canvas_composite(text);
        if (op >= 0) {
          raster.set_operator(c->cr, op);
          valid = 1;
        }
      }
      if (dest == s->cap && token_in("butt round square", text)) {
        raster.set_line_cap(c->cr, !strcmp(text, "butt")    ? CAIRO_LINE_CAP_BUTT
                                   : !strcmp(text, "round") ? CAIRO_LINE_CAP_ROUND
                                                            : CAIRO_LINE_CAP_SQUARE);
        valid = 1;
      }
      if (dest == s->join && token_in("miter bevel round", text)) {
        raster.set_line_join(c->cr, !strcmp(text, "miter")   ? CAIRO_LINE_JOIN_MITER
                                    : !strcmp(text, "round") ? CAIRO_LINE_JOIN_ROUND
                                                             : CAIRO_LINE_JOIN_BEVEL);
        valid = 1;
      }
      if (valid) {
        strcpy(dest, text);
      }
      free(text);
    }
    return zx_utf8(r, dest);
  }
  if (!set &&
      token_in(
          "getContextAttributes isContextLost reset save restore getTransform "
          "setTransform transform "
          "resetTransform translate rotate scale getLineDash setLineDash "
          "createImageData getImageData putImageData drawImage fillRect strokeRect "
          "clearRect beginPath closePath rect roundRect moveTo lineTo arc arcTo "
          "ellipse "
          "quadraticCurveTo bezierCurveTo fill stroke clip isPointInPath "
          "createPattern createLinearGradient createRadialGradient createConicGradient "
          "isPointInStroke drawFocusIfNeeded fillText strokeText measureText",
          name)) {
    return canvas_bound(r, surface, args[1]);
  }
  return zx_void();
}

static ZxValue gpu_canvas(ZxRuntime *, Canvas *);

static ZxValue canvas_get_context(ZxRuntime *r, Canvas *c, ZxValue surface,
                                  const ZxValue *args, size_t count) {
  if (!count) {
    return zx_null();
  }
  char *id = zx_to_utf8(r, args[0]);
  int mode = !strcmp(id, "2d")                                           ? CANVAS_2D
             : !strcmp(id, "webgl") || !strcmp(id, "experimental-webgl") ? CANVAS_WEBGL
             : !strcmp(id, "webgl2")                                     ? CANVAS_WEBGL2
             : !strcmp(id, "webgpu")                                     ? CANVAS_WEBGPU
             : !strcmp(id, "bitmaprenderer") ? CANVAS_RENDERER
                                             : CANVAS_UNBOUND;
  free(id);
  int extended = 0, floating = 0;
  if (mode == CANVAS_2D && count > 1 && args[1].type == ZX_OBJECT) {
    ZxValue mapping = field(r, args[1], "toneMapping");
    if (mapping.type != ZX_VOID && mapping.type != ZX_NULL) {
      if (!webidl_object(mapping)) {
        dom_exception(r, "TypeError", "expected tone mapping options");
      }
      ZxValue value = field(r, mapping, "mode");
      if (value.type != ZX_VOID) {
        value = zx_text(r, value);
        extended = zx_same_value(value, zx_utf8(r, "extended"));
        if (!extended && !zx_same_value(value, zx_utf8(r, "standard"))) {
          dom_exception(r, "TypeError", "invalid tone mapping mode");
        }
      }
    }
  }
  if (mode == CANVAS_2D && count > 1 && args[1].type == ZX_OBJECT) {
    ZxValue type = field(r, args[1], "colorType");
    if (type.type != ZX_VOID) {
      type = zx_text(r, type);
      floating = zx_same_value(type, zx_utf8(r, "float16"));
      if (!floating && !zx_same_value(type, zx_utf8(r, "unorm8"))) {
        dom_exception(r, "TypeError", "invalid canvas color type");
      }
    }
  }
  if (!mode || (c->mode && mode != c->mode)) {
    return zx_null();
  }
  if (mode == CANVAS_WEBGPU) {
    return gpu_canvas(r, c);
  }
  if (mode == CANVAS_WEBGL || mode == CANVAS_WEBGL2) {
    return webgl_context(r, c, surface, mode, count > 1 ? args[1] : zx_void());
  }
  if (!c->mode) {
    c->mode = mode;
    c->extended_range = extended;
    c->floating = floating;
    int rebuild = floating;
    if (count > 1 && args[1].type == ZX_OBJECT) {
      if (mode == CANVAS_2D) {
        c->frequent_reads = zx_truth(field(r, args[1], "willReadFrequently"));
        c->desynchronized = zx_truth(field(r, args[1], "desynchronized"));
        ZxValue space = field(r, args[1], "colorSpace");
        if (space.type != ZX_VOID) {
          char word[16];
          member_name(zx_text(r, space), word);
          if (!token_in("srgb display-p3", word)) {
            dom_exception(r, "TypeError", "unknown color space");
          }
          c->wide_gamut = !strcmp(word, "display-p3");
        }
      }
      ZxValue alpha = field(r, args[1], "alpha");
      if (alpha.type != ZX_VOID && !zx_truth(alpha)) {
        c->opaque = 1;
        c->pending_opaque = c->kind == CANVAS_ELEMENT && mode == CANVAS_2D;
        rebuild = 1;
      }
    }
    if (rebuild) { /* The backing store has another format. */
      canvas_resize(r, c, c->asked_width, c->asked_height);
    }
    canvas_check_backing(r, c, surface);
    c->context = zx_userdata(r, &context_class, NULL,
                             zx_native_closure(r, context_access, &surface, 1));
    const char *name = mode == CANVAS_RENDERER ? "ImageBitmapRenderingContext"
                       : c->kind == CANVAS_OFFSCREEN
                           ? "OffscreenCanvasRenderingContext2D"
                           : "CanvasRenderingContext2D";
    canvas_prototype(r, c->context, name);
  }
  return c->context;
}

static void canvas_dashes(Canvas *c, ZxValue array) {
  if (array.type != ZX_ARRAY || array.heap->length > INT_MAX / 2) {
    return;
  }
  size_t n = array.heap->length, count = (n % 2) ? 2 * n : n;
  double *values = count ? malloc(count * sizeof *values) : NULL;
  if (count && !values) {
    zx_error("cannot allocate dash pattern");
  }
  double sum = 0;
  for (size_t i = 0; i < count; i++) {
    ZxValue entry = array.heap->items[i % n];
    if (entry.type != ZX_NUMBER || !isfinite(entry.number) || entry.number < 0) {
      free(values);
      return;
    }
    values[i] = entry.number;
    sum += entry.number;
  }
  if (!sum) {
    count = 0;
    free(values);
    values = NULL;
  }
  free(c->state->dash);
  c->state->dash = values;
  c->state->dash_count = count;
  raster.set_dash(c->cr, values, (int)count, c->state->dash_offset);
}

static void canvas_save(Canvas *c) {
  CanvasState *state = malloc(sizeof *state);
  if (!state) {
    zx_error("cannot save canvas state");
  }
  *state = *c->state;
  state->previous = c->state;
  if (state->dash_count) {
    size_t bytes = state->dash_count * sizeof *state->dash;
    state->dash = malloc(bytes);
    if (!state->dash) {
      free(state);
      zx_error("cannot save dash pattern");
    }
    memcpy(state->dash, c->state->dash, bytes);
  }
  c->state = state;
  raster.save(c->cr);
}

static void canvas_close_bitmap(Canvas *image) {
  canvas_dispose(image);
  image->closed = 1;
  image->width = image->height = 0;
}

static ZxValue canvas_transfer(ZxRuntime *r, Canvas *c, const ZxValue *args, size_t n) {
  if (c->mode == CANVAS_RENDERER) {
    Canvas *image = n ? canvas_source(r, args[0]) : NULL;
    if (n && args[0].type == ZX_NULL) {
      canvas_resize(r, c, c->width, c->height);
      return zx_void();
    }
    if (!image || image->kind != CANVAS_BITMAP) {
      dom_exception(r, "InvalidStateError", "expected a live ImageBitmap");
    }
    canvas_resize(r, c, image->width, image->height);
    canvas_draw_image(c, image, 0, 0, c->width, c->height, 0, 0, c->width, c->height);
    canvas_close_bitmap(image);
    return zx_void();
  }
  if (!c->mode) {
    dom_exception(r, "InvalidStateError", "canvas has no rendering context");
  }
  ZxValue result = canvas_new(r, CANVAS_BITMAP, NULL, c->width, c->height);
  Canvas *image = zx_userdata_data(result, &canvas_class);
  if (c->floating) {
    image->floating = 1;
    canvas_resize(r, image, c->width, c->height);
  }
  webgl_snapshot(r, c);
  canvas_draw_image(image, c, 0, 0, c->width, c->height, 0, 0, c->width, c->height);
  if (c->gl) {
    webgl_resize(c->gl, c->width, c->height);
  }
  raster.surface_flush(c->surface);
  if (c->width && c->height) {
    memset(raster.image_surface_get_data(c->surface), 0,
           (size_t)c->height * raster.image_surface_get_stride(c->surface));
    raster.surface_mark_dirty(c->surface);
  }
  return result;
}

static ZxValue canvas_capture_stream(ZxRuntime *, Canvas *, const ZxValue *, size_t);

static ZxValue canvas_blob(ZxRuntime *, Canvas *, ZxValue, ZxValue);

static ZxValue canvas_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  ZxValue surface = fn.heap->items[0];
  Canvas *c = zx_userdata_data(surface, &canvas_class);
  char name[64];
  member_name(fn.heap->items[1], name);
  cairo_t *cr = c->cr;
  if (!strcmp(name, "transferControlToOffscreen")) {
    if (c->mode || c->offscreen.type == ZX_USERDATA) {
      dom_exception(r, "InvalidStateError",
                    "Canvas already has a context or placeholder");
    }
    c->offscreen = canvas_new(r, CANVAS_OFFSCREEN, NULL, c->width, c->height);
    canvas_prototype(r, c->offscreen, "OffscreenCanvas");
    return c->offscreen;
  }
  if (!strcmp(name, "getContext")) {
    if (c->offscreen.type == ZX_USERDATA) {
      dom_exception(r, "InvalidStateError", "Canvas has transferred control");
    }
    return canvas_get_context(r, c, surface, args, count);
  }
  if (!strcmp(name, "captureStream")) {
    return canvas_capture_stream(r, c, args, count);
  }
  if (!strcmp(name, "toBlob") || !strcmp(name, "convertToBlob")) {
    int callback = !strcmp(name, "toBlob");
    if (callback && (!count || args[0].type != ZX_FUNCTION)) {
      dom_exception(r, "TypeError", "Expected a blob callback");
    }
    ZxValue type = callback ? (count > 1 ? args[1] : zx_void())
                   : count  ? init_field(r, args[0], "type", zx_void())
                            : zx_void();
    ZxValue quality = callback ? (count > 2 ? args[2] : zx_void())
                      : count  ? init_field(r, args[0], "quality", zx_number(1))
                               : zx_number(1);
    if (c->offscreen.type == ZX_USERDATA) {
      c = zx_userdata_data(c->offscreen, &canvas_class);
    }
    ZxValue blob = canvas_blob(r, c, type, quality);
    if (callback) {
      queue_task(r, args[0], zx_array(r, &blob, 1), 0, 0, 0);
      return zx_void();
    }
    if (blob.type == ZX_NULL) {
      return zx_promise_reject(
          r, zx_promise_new(r),
          dom_error(r, c->width && c->height ? "EncodingError" : "IndexSizeError",
                    "Cannot encode canvas"));
    }
    return zx_promise_resolve(r, zx_promise_new(r), blob);
  }
  if (!strcmp(name, "toDataURL")) {
    if (c->offscreen.type == ZX_USERDATA) {
      c = zx_userdata_data(c->offscreen, &canvas_class);
    }
    webgl_snapshot(r, c);
    return canvas_data_url(r, c, count ? args[0] : zx_void(),
                           count > 1 ? args[1] : zx_void());
  }
  if (!strcmp(name, "close")) {
    canvas_close_bitmap(c);
    return zx_void();
  }
  if (c->players.type == ZX_ARRAY &&
      token_in("fillRect strokeRect clearRect fill stroke fillText strokeText "
               "drawImage putImageData transferFromImageBitmap",
               name)) {
    canvas_changed(r, c, zx_void());
  }
  if (token_in("transferToImageBitmap transferFromImageBitmap", name)) {
    return canvas_transfer(r, c, args, count);
  }
  if (token_in("arcTo roundRect", name)) {
    canvas_path_corner(r, c, !strcmp(name, "arcTo"), args, count);
    return zx_void();
  }
  if (!strcmp(name, "addPath")) {
    canvas_add_path(r, cr, args, count);
    return zx_void();
  }
  if (token_in(
          "createPattern createLinearGradient createRadialGradient createConicGradient",
          name)) {
    return canvas_create_paint(r, name, args, count);
  }
  if (!strcmp(name, "isContextLost")) {
    return zx_boolean(c->lost || raster.status(cr) ||
                      raster.surface_status(c->surface));
  }
  if (c->lost && token_in("fillRect strokeRect clearRect fill stroke fillText "
                          "strokeText drawImage putImageData drawFocusIfNeeded",
                          name)) {
    return zx_void();
  }
  if (!strcmp(name, "getContextAttributes")) {
    ZxValue object = zx_object(r, NULL, NULL, 0);
    ZxValue mapping = zx_object(r, NULL, NULL, 0);
    put(r, mapping, "mode", zx_utf8(r, c->extended_range ? "extended" : "standard"));
    put(r, object, "toneMapping", mapping);
    put(r, object, "willReadFrequently", zx_boolean(c->frequent_reads));
    put(r, object, "desynchronized", zx_boolean(c->desynchronized));
    put(r, object, "colorType", zx_utf8(r, c->floating ? "float16" : "unorm8"));
    put(r, object, "colorSpace", zx_utf8(r, c->wide_gamut ? "display-p3" : "srgb"));
    put(r, object, "alpha", zx_boolean(!c->opaque));
    return object;
  }
  if (token_in("fillText strokeText measureText", name)) {
    return canvas_text(r, c, name, args, count);
  }
  double v[10] = {0};
  for (size_t i = 0; i < count && i < 10; i++) {
    if (args[i].type == ZX_NUMBER) {
      if (!isfinite(args[i].number)) {
        return zx_void();
      }
      v[i] = args[i].number;
    }
  }
  if (c->pending_opaque &&
      token_in("save resetTransform setTransform transform translate scale rotate clip "
               "isPointInPath isPointInStroke",
               name)) {
    c->pending_opaque = 0;
  }
  if (!strcmp(name, "reset")) {
    canvas_resize(r, c, c->asked_width, c->asked_height);
  } else if (!strcmp(name, "save")) {
    canvas_save(c);
  } else if (!strcmp(name, "restore")) {
    if (c->state->previous) {
      canvas_pop(c);
      raster.restore(cr);
    }
  } else if (!strcmp(name, "setLineDash") && count) {
    canvas_dashes(c, args[0]);
  } else if (!strcmp(name, "getLineDash")) {
    ZxValue result = zx_array(r, NULL, 0);
    for (size_t i = 0; i < c->state->dash_count; i++) {
      push(r, result, zx_number(c->state->dash[i]));
    }
    return result;
  } else if (!strcmp(name, "getTransform")) {
    cairo_matrix_t m;
    raster.get_matrix(cr, &m);
    ZxValue matrix = zx_object(r, NULL, NULL, 0);
    double values[] = {m.xx, m.yx, m.xy, m.yy, m.x0, m.y0};
    for (int i = 0; i < 6; i++) {
      char key[] = {(char)('a' + i), 0};
      put(r, matrix, key, zx_number(values[i]));
    }
    return matrix;
  } else if (!strcmp(name, "resetTransform") ||
             (!strcmp(name, "setTransform") &&
              (!count ||
               (count == 1 && (args[0].type == ZX_VOID || args[0].type == ZX_NULL))))) {
    raster.identity_matrix(cr);
  } else if (!strcmp(name, "setTransform") && count == 1) {
    double m[6];
    if (canvas_matrix_2d(r, args[0], m) && m[0] * m[3] != m[1] * m[2]) {
      cairo_matrix_t matrix = {m[0], m[1], m[2], m[3], m[4], m[5]};
      raster.set_matrix(c->cr, &matrix);
    }
  } else if (token_in("transform setTransform", name) && count >= 6) {
    cairo_matrix_t matrix = {v[0], v[1], v[2], v[3], v[4], v[5]};
    if (v[0] * v[3] != v[1] * v[2]) {
      if (!strcmp(name, "setTransform")) {
        raster.set_matrix(cr, &matrix);
      } else {
        raster.transform(cr, &matrix);
      }
    }
  } else if (!strcmp(name, "translate")) {
    raster.translate(cr, v[0], v[1]);
  } else if (!strcmp(name, "scale")) {
    if (v[0] && v[1]) {
      raster.scale(cr, v[0], v[1]);
    }
  } else if (!strcmp(name, "rotate")) {
    raster.rotate(cr, v[0]);
  } else if (!strcmp(name, "beginPath")) {
    raster.new_path(cr);
  } else if (!strcmp(name, "closePath")) {
    raster.close_path(cr);
  } else if (!strcmp(name, "moveTo")) {
    raster.move_to(cr, v[0], v[1]);
  } else if (!strcmp(name, "lineTo")) {
    raster.line_to(cr, v[0], v[1]);
  } else if (!strcmp(name, "bezierCurveTo")) {
    raster.curve_to(cr, v[0], v[1], v[2], v[3], v[4], v[5]);
  } else if (!strcmp(name, "quadraticCurveTo")) {
    canvas_quad(cr, v[0], v[1], v[2], v[3]);
  } else if (token_in("arc ellipse", name)) {
    int ellipse = !strcmp(name, "ellipse"), index = ellipse ? 5 : 3;
    double rx = v[2], ry = ellipse ? v[3] : rx;
    if (rx < 0 || ry < 0) {
      dom_exception(r, "IndexSizeError", "negative arc radius");
    }
    if (rx && ry) {
      raster.save(cr);
      raster.translate(cr, v[0], v[1]);
      if (ellipse) {
        raster.rotate(cr, v[4]);
      }
      raster.scale(cr, rx, ry);
      int reverse = count > (size_t)index + 2 && zx_truth(args[index + 2]);
      (reverse ? raster.arc_negative : raster.arc)(cr, 0, 0, 1, v[index], v[index + 1]);
      raster.restore(cr);
    }
  } else if (!strcmp(name, "rect")) {
    raster.rectangle(cr, v[0], v[1], v[2], v[3]);
  } else if (token_in("fillRect clearRect strokeRect", name)) {
    if (!v[2] && !v[3]) {
      return zx_void();
    }
    c->pending_opaque = 0;
    cairo_path_t *saved = raster.copy_path(cr);
    raster.new_path(cr);
    raster.rectangle(cr, v[0], v[1], v[2], v[3]);
    canvas_paint_path(c, !strcmp(name, "strokeRect"), !strcmp(name, "clearRect"));
    canvas_restore_path(cr, saved);
  } else if (token_in(
                 "fill stroke clip isPointInPath isPointInStroke drawFocusIfNeeded",
                 name)) {
    Canvas *path = count ? zx_userdata_data(args[0], &canvas_class) : NULL;
    int offset = path && path->kind == CANVAS_PATH;
    cairo_path_t *saved = NULL;
    if (offset) {
      saved = raster.copy_path(cr);
      raster.new_path(cr);
      canvas_append(cr, path->cr);
    }
    int even = 0;
    if (count && args[count - 1].type == ZX_STRING) {
      char *rule = zx_to_utf8(r, args[count - 1]);
      even = !strcmp(rule, "evenodd");
      free(rule);
    }
    raster.set_fill_rule(cr, even ? CAIRO_FILL_RULE_EVEN_ODD : CAIRO_FILL_RULE_WINDING);
    ZxValue result = zx_void();
    if (!strcmp(name, "clip")) {
      raster.clip_preserve(cr);
    } else if (token_in("isPointInPath isPointInStroke", name)) {
      double x = v[offset], y = v[offset + 1];
      raster.device_to_user(cr, &x, &y);
      result = zx_boolean(!strcmp(name, "isPointInPath") ? raster.in_fill(cr, x, y)
                                                         : raster.in_stroke(cr, x, y));
    } else if (!strcmp(name, "drawFocusIfNeeded")) {
      Node *target =
          count > (size_t)offset ? zx_userdata_data(args[offset], &node_class) : NULL;
      Node *owner = zx_userdata_data(c->owner, &node_class);
      if (owner && target &&
          zx_userdata_data(tree_root(owner)->focus, &node_class) == target) {
        for (Node *p = parent(target); p; p = parent(p)) {
          if (p == owner) {
            c->pending_opaque = 0;
            raster.save(cr);
            raster.set_source_rgba(cr, 0.1, 0.4, 0.95, 1);
            raster.set_line_width(cr, 2);
            raster.stroke_preserve(cr);
            raster.restore(cr);
            break;
          }
        }
      }
    } else {
      if (c->pending_opaque) {
        cairo_path_t *current = raster.copy_path(cr);
        c->pending_opaque = !current->num_data;
        raster.path_destroy(current);
      }
      canvas_paint_path(c, !strcmp(name, "stroke"), 0);
    }
    raster.set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
    canvas_restore_path(cr, saved);
    return result;
  } else if (!strcmp(name, "getImageData")) {
    return canvas_read_pixels(r, c, canvas_integer(v[0]), canvas_integer(v[1]),
                              canvas_integer(v[2]), canvas_integer(v[3]),
                              count > 4 ? args[4] : zx_void());
  } else if (!strcmp(name, "createImageData")) {
    if (count == 1) {
      v[0] = field(r, args[0], "width").number;
      v[1] = field(r, args[0], "height").number;
    }
    return canvas_image_data(r, abs(canvas_integer(v[0])), abs(canvas_integer(v[1])),
                             zx_void(),
                             count == 1  ? args[0]
                             : count > 2 ? args[2]
                                         : zx_void(),
                             c->wide_gamut);
  } else if (!strcmp(name, "putImageData") && count >= 3) {
    canvas_write_pixels(r, c, args[0], canvas_integer(v[1]), canvas_integer(v[2]),
                        count >= 7 ? v + 3 : NULL);
  } else if (!strcmp(name, "drawImage") && (count == 3 || count == 5 || count == 9)) {
    Canvas *src = canvas_source(r, args[0]);
    if (!src) {
      dom_exception(r, "InvalidStateError", "invalid canvas image source");
    }
    if (count == 9) {
      canvas_draw_image(c, src, v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8]);
    } else {
      canvas_draw_image(c, src, 0, 0, src->width, src->height, v[1], v[2],
                        count == 5 ? v[3] : src->width,
                        count == 5 ? v[4] : src->height);
    }
  } else {
    dom_exception(r, "TypeError", "invalid canvas method arguments");
  }
  return zx_void();
}

static ZxValue canvas_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  char name[64];
  member_name(fn.heap->items[0], name);
  if (!strcmp(name, "Path2D")) {
    ZxValue path = canvas_new(r, CANVAS_PATH, NULL, 1, 1);
    Canvas *c = zx_userdata_data(path, &canvas_class);
    if (count && args[0].type == ZX_STRING) {
      char *text = zx_to_utf8(r, args[0]);
      if (!canvas_svg_path(c->cr, text)) {
        raster.new_path(c->cr);
      }
      free(text);
    } else if (count) {
      Canvas *other = zx_userdata_data(args[0], &canvas_class);
      if (other && other->kind == CANVAS_PATH) {
        canvas_append(c->cr, other->cr);
      }
    }
    return path;
  }
  if (!strcmp(name, "createImageBitmap")) {
    /* A promise-returning operation rejects even when option conversion throws. */
    ZxValue result;
    if (!zx_protected_call(r, zx_native_closure(r, canvas_make_bitmap, NULL, 0), args,
                           count, &result)) {
      return zx_promise_reject(r, zx_promise_new(r), result);
    }
    ZxValue promise = zx_promise_new(r);
    zx_promise_resolve(r, promise, result);
    return promise;
  }
  if (count < 2) {
    dom_exception(r, "TypeError", "missing bitmap dimensions");
  }
  if (!strcmp(name, "ImageData") && args[0].type == ZX_USERDATA) {
    int width = canvas_integer(args[1].number);
    int height = count > 2 && args[2].type == ZX_NUMBER ? canvas_integer(args[2].number)
                 : width > 0
                     ? canvas_integer(field(r, args[0], "length").number / (width * 4.))
                     : 0;
    return canvas_image_data(r, width, height, args[0],
                             count > 3                                ? args[3]
                             : count > 2 && args[2].type == ZX_OBJECT ? args[2]
                                                                      : zx_void(),
                             0);
  }
  int w = canvas_integer(args[0].number), h = canvas_integer(args[1].number);
  if (!strcmp(name, "ImageData")) {
    return canvas_image_data(r, w, h, zx_void(), count > 2 ? args[2] : zx_void(), 0);
  }
  return canvas_new(r, CANVAS_OFFSCREEN, NULL, w, h);
}

static void canvas_globals(ZxRuntime *r, ZxValue fields) {
  static const char *const interfaces[] = {"CanvasRenderingContext2D",
                                           "OffscreenCanvasRenderingContext2D",
                                           "ImageBitmapRenderingContext",
                                           "ImageBitmap",
                                           "TextMetrics",
                                           "CanvasGradient",
                                           "CanvasPattern"};
  for (size_t i = 0; i < sizeof interfaces / sizeof *interfaces; i++) {
    ZxValue type = zx_native_closure(r, illegal_constructor, NULL, 0);
    put(r, fields, interfaces[i], type);
    give_prototype(r, type, zx_utf8(r, interfaces[i]));
  }
  static const char *const names[] = {"Path2D", "ImageData", "OffscreenCanvas",
                                      "createImageBitmap"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    ZxValue key = zx_utf8(r, names[i]);
    zx_set(r, fields, key, zx_native_closure(r, canvas_constructor, &key, 1));
  }
}
