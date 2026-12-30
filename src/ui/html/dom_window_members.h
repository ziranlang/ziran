/* The members of a window that it makes when a program first asks for them: the names
 * of the language itself, and what a browser says about its screen. */

static const char window_values[] =
    "clientInformation devicePixelRatio name offscreenBuffering outerHeight "
    "outerWidth pageXOffset screenLeft screenTop screenX screenY scrollX status";
static const char window_functions[] =
    "alert blur cancelIdleCallback captureEvents close confirm focus moveBy moveTo "
    "prompt "
    "releaseEvents reportError requestIdleCallback resizeBy resizeTo scroll scrollBy "
    "scrollTo";

static const char crypto_globals[] = "Crypto CryptoKey SubtleCrypto crypto";

static int late_member(const char *name) {
  return token_in(crypto_globals, name) || token_in(language_names, name) ||
         token_in(window_values, name) || token_in(window_functions, name);
}

/* scrollTo(x, y), scrollTo({ top }) and scrollBy */
static void scroll_window(ZxRuntime *r, Node *doc, const char *name,
                          const ZxValue *args, size_t count) {
  double x, y;
  scroll_places(r, "Window", name, args, count, &x, &y);
  if (isfinite(y)) {
    scroll_page(r, doc, y + (!strcmp(name, "scrollBy") ? doc->scroll_y : 0));
  }
}

/* deadline.timeRemaining() */
static ZxValue idle_time(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)r;
  (void)args;
  (void)count;
  return zx_number(fmax(0, fn.heap->items[0].number + 50 - monotonic_ms()));
}

static ZxValue idle_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  ZxValue deadline = zx_object(r, NULL, NULL, 0), start = zx_number(monotonic_ms());
  ZxValue fields = unwrap(fn.heap->items[1])->window.heap->items[0].heap->items[1];
  link_parent(r, deadline, class_prototype(r, fields, "IdleDeadline"));
  define_hidden(r, deadline, "didTimeout", zx_boolean(0), 0);
  define_hidden(r, deadline, "timeRemaining",
                zx_native_closure(r, idle_time, &start, 1), 1);
  return zx_call(r, fn.heap->items[0], &deadline, 1);
}

/* The functions of window_functions. FN holds the document and the name. */
static ZxValue window_function(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  Node *doc = unwrap(fn.heap->items[0]);
  char name[64];
  member_name(fn.heap->items[1], name);
  if (token_in("scroll scrollTo scrollBy", name)) {
    scroll_window(r, doc, name, args, count);
  } else if (!strcmp(name, "requestIdleCallback")) {
    if (!count || args[0].type != ZX_FUNCTION) {
      failed(r, "TypeError", "Window", name,
             count ? "parameter 1 is not of type 'Function'."
                   : "1 argument required, but only 0 present.");
    }
    if (count > 1 && args[1].type == ZX_OBJECT) {
      ZxValue limit = field(r, args[1], "timeout"); /* It never has to wait for that. */
      if (limit.type != ZX_VOID) {
        webidl_uint32(r, limit);
      }
    }
    ZxValue kept[] = {args[0], doc->self};
    return document_task(r, doc->self, zx_native_closure(r, idle_call, kept, 2),
                         zx_array(r, NULL, 0), 1, 0, 0);
  } else if (!strcmp(name, "cancelIdleCallback")) {
    zx_call(r, field(r, doc->window, "clearTimeout"), args, count);
  } else if (!strcmp(name, "reportError")) {
    need_arguments(r, "Window", name, count, 1);
    script_error(r, doc, args[0]);
  } else if (!strcmp(name, "focus") && !doc->closed) {
    Node *current = zx_userdata_data(doc->focus, &node_class);
    if (element_in(current, "iframe frame")) {
      focus_node(r, current, 0);
    }
    while (doc->frame.type == ZX_USERDATA) {
      Node *frame = unwrap(doc->frame);
      focus_node(r, frame, 1);
      doc = tree_root(frame);
    }
  } else if (!strcmp(name, "close") &&
             field(r, doc->window.heap->items[0].heap->items[1], "opener").type ==
                 ZX_USERDATA) {
    doc->closed = 1;
  }
  return zx_void(); /* A host without windows of its own moves and focuses none. */
}

/* Calls the function of the window that is the receiver, or else of the one that the
 * function comes from. The context holds the document and the name. */
static ZxValue window_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  (void)count;
  ZxValue pair[] = {args[0].heap->items[0], args[0].heap->items[1]};
  ZxValue self = args[1].heap->items[0];
  if (self.type == ZX_USERDATA && !strcmp(self.heap->userdata_class->name, "Window")) {
    pair[0] = self.heap->items[0].heap->items[0];
  }
  char name[64];
  member_name(pair[1], name);
  ZxValue run = zx_native_closure(
      r, token_in("alert confirm prompt", name) ? window_action : window_function, pair,
      2);
  return zx_call(r, run, args[1].heap->items + 1, args[1].heap->length - 1);
}

#include "dom_crypto.h"
#include "dom_display.h"

static ZxValue window_value(ZxRuntime *r, Node *doc, const char *name) {
  if (!strcmp(name, "devicePixelRatio")) {
    return zx_number(1);
  }
  if (token_in("outerWidth outerHeight", name)) {
    return zx_number(viewport_size(r, doc, !strcmp(name, "outerWidth")));
  }
  if (!strcmp(name, "clientInformation")) {
    return field(r, doc->window, "navigator");
  }
  if (!strcmp(name, "offscreenBuffering")) {
    return zx_boolean(1);
  }
  if (token_in("name status", name)) {
    const char *own = doc->frame.type == ZX_USERDATA && !strcmp(name, "name")
                          ? attribute(unwrap(doc->frame), "name")
                          : NULL;
    return zx_utf8(r, own ? own : "");
  }
  return zx_number(0);
}

#include "dom_library.h"
#include "dom_members.h"

/* The member NAME of the window of DOC that nobody has asked for or written before. */
static ZxValue make_member(ZxRuntime *r, Node *doc, ZxValue accessor, ZxValue key,
                           const char *name) {
  ZxValue result;
  if (token_in(window_values, name)) {
    return window_value(r, doc, name);
  } else if (token_in(window_functions, name)) {
    ZxValue pair[] = {doc->self, key};
    result = receiver_function(
        r, window_call, zx_array(r, pair, 2), name,
        token_in("cancelIdleCallback reportError requestIdleCallback", name));
  } else if (token_in(crypto_globals, name)) {
    ZxValue fields = accessor.heap->items[1], flags = accessor.heap->items[2];
    const char *const classes[] = {"Crypto", "CryptoKey", "SubtleCrypto"};
    ZxValue crypto = window_crypto(r, fields);
    put(r, fields, "crypto", crypto);
    put(r, flags, "crypto",
        zx_number(PROPERTY_WRITE | PROPERTY_CONFIG | PROPERTY_ENUM));
    for (int i = 0; i < 3; i++) {
      put(r, flags, classes[i], zx_number(PROPERTY_WRITE | PROPERTY_CONFIG));
    }
    return field(r, fields, name);
  } else if (token_in(language_names, name)) {
    result = language_value(r, doc->self, key);
  } else {
    return name[0] != '_' && run_library(r, doc, accessor.heap->items[1],
                                         accessor.heap->items[2], name)
               ? zx_get(r, accessor.heap->items[1], key)
               : zx_void();
  }
  int constant = token_in("Infinity NaN undefined", name);
  zx_set(r, accessor.heap->items[2], key,
         zx_number(constant ? 0 : PROPERTY_WRITE | PROPERTY_CONFIG));
  zx_set(r, accessor.heap->items[1], key, result);
  return result;
}

#include "../css/motion.h"

/* Web Animations. Effects retain independent snapshots of their input. A
 * document samples its timelines once per task, so seeks within a task are
 * synchronous and all attached effects see the same clock. */
enum {
  WA_ANIMATION,
  WA_EFFECT,
  WA_KEYFRAMES,
  WA_TIMELINE,
  WA_DOCUMENT,
  WA_SCROLL,
  WA_VIEW,
  WA_CSS,
  WA_TRANSITION,
  WA_CLASSES
};

static const char *const wa_names[] = {
    "Animation",         "AnimationEffect",  "KeyframeEffect",
    "AnimationTimeline", "DocumentTimeline", "ScrollTimeline",
    "ViewTimeline",      "CSSAnimation",     "CSSTransition"};

enum { WA_KIND, WA_DOC, WA_ORIGIN };

enum {
  WE_TARGET = 2,
  WE_TIMING,
  WE_FRAMES,
  WE_COMPOSITE,
  WE_PSEUDO,
  WE_OWNER,
  WE_COUNT
};

enum {
  WA_EFFECT_SLOT = 2,
  WA_CLOCK,
  WA_ID,
  WA_START,
  WA_TIME,
  WA_RATE,
  WA_STATE,
  WA_PENDING,
  WA_REPLACE,
  WA_READY,
  WA_FINISHED,
  WA_ONFINISH,
  WA_ONCANCEL,
  WA_ONREMOVE,
  WA_RANGE_START,
  WA_RANGE_END,
  WA_CSS_NAME,
  WA_COUNT
};

enum { WA_IDLE, WA_RUNNING, WA_PAUSED, WA_DONE };

static const char *const wa_states[] = {"idle", "running", "paused", "finished"};

static _Noreturn void wa_error(ZxRuntime *r) {
  dom_exception(r, "TypeError", "Invalid Web Animation value");
}

static ZxValue wa_get(ZxRuntime *r, ZxValue dict, const char *name) {
  return webidl_object(dict) ? field(r, dict, name) : zx_void();
}

static ZxValue wa_enum(ZxRuntime *r, ZxValue v, const char *values) {
  char name[64];
  v = zx_text(r, v);
  member_name(v, name);
  if (!*name || !token_in(values, name)) {
    wa_error(r);
  }
  return v;
}

static ZxValue *wa_data(ZxRuntime *r, ZxValue obj, int kind) {
  if (kind == WA_ANIMATION) {
    obj = hidden_state(r, obj);
  }
  ZxValue s = webidl_state(r, obj, HOST_ANIMATION_KEY);
  int actual = (int)s.heap->items[WA_KIND].number;
  if (actual != kind &&
      !(kind == WA_ANIMATION && (actual == WA_CSS || actual == WA_TRANSITION)) &&
      !(kind == WA_SCROLL && actual == WA_VIEW) &&
      !(kind == WA_TIMELINE &&
        (actual == WA_DOCUMENT || actual == WA_SCROLL || actual == WA_VIEW))) {
    wa_error(r);
  }
  return s.heap->items;
}

static ZxValue wa_object(ZxRuntime *r, Node *doc, int kind, ZxValue state) {
  const char *name = wa_names[kind];
  ZxValue fields = doc->window.heap->items[0].heap->items[1],
          proto = class_prototype(r, fields, name);
  state.heap->items[WA_KIND] = zx_number(kind);
  state.heap->items[WA_DOC] = doc->self;
  if (kind == WA_ANIMATION || kind == WA_CSS || kind == WA_TRANSITION) {
    ZxValue registry = own_fields(r);
    ZxValue slots[] = {registry, host_state(r).heap->items[HOST_ANIMATION_KEY],
                       zx_utf8(r, "Object"), state};
    zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), slots, 4);
    return with_state(r, name, registry, proto);
  }
  return webidl_instance(r, HOST_ANIMATION_KEY, name, state, proto);
}

static double wa_number(ZxRuntime *r, ZxValue v) {
  double n = webidl_number(r, v).number;
  if (!isfinite(n)) {
    wa_error(r);
  }
  return n;
}

static ZxValue wa_timeline(ZxRuntime *r, Node *doc, double origin) {
  ZxValue slots[] = {zx_void(), zx_void(), zx_number(origin)};
  return wa_object(r, doc, WA_DOCUMENT, zx_array(r, slots, 3));
}

/* A view timeline derives its scroll source from the live ancestor chain. */
enum { WT_AXIS = 2, WT_NODE, WT_INSET_START, WT_INSET_END, WT_COUNT };

static ZxValue wa_target(ZxRuntime *, ZxValue);

static Node *wa_source(ZxRuntime *r, ZxValue *s) {
  Node *node = zx_userdata_data(s[WT_NODE], &node_class);
  if (s[WA_KIND].number == WA_SCROLL || !node) {
    return node;
  }
  if (!in_page(node)) {
    return NULL;
  }
  for (Node *p = parent(node); p && p->html.type == HTML_ELEMENT; p = parent(p)) {
    if (scrolls(r, p) || element_in(p, "html")) {
      return p;
    }
  }
  return NULL;
}

/* Offsets are lengths or percentages. Percentages remain relative until
 * a sample, so changing the size of the scrollport also moves the range. */
static ZxValue wa_offset(ZxRuntime *r, const char *text, int allow_auto) {
  if (allow_auto && !strcmp(text, "auto")) {
    return zx_void();
  }
  char *unit;
  double value = ascii_strtod(text, &unit);
  if (unit == text || !isfinite(value)) {
    wa_error(r);
  }
  int id = !*unit && !value ? OM_LENGTH : om_lookup(unit);
  if (id < 0 || (id != OM_PERCENT && om_units[id].dim != OM_LENGTH)) {
    wa_error(r);
  }
  return om_unit(r, value, id);
}

static double wa_distance(ZxRuntime *r, ZxValue value, double base, Node *node) {
  if (value.type == ZX_VOID) {
    return 0;
  }
  ZxValue *data = om_require(r, value, OM_UNIT);
  int unit = (int)data[OM_EXTRA].number;
  if (unit == OM_PERCENT) {
    return base * data[OM_VALUE].number / 100;
  }
  if (om_units[unit].factor) {
    return data[OM_VALUE].number * om_units[unit].factor;
  }
  char text[CSS_VALUE];
  om_text(r, value, text);
  return used_length(r, node, text, base);
}

static ZxValue wa_scroll_timeline(ZxRuntime *r, Node *doc, int kind, ZxValue opts) {
  int view = kind == WA_VIEW;
  ZxValue state = zx_array(r, NULL, WT_COUNT);
  ZxRoots roots = {r->roots, &state, 1};
  r->roots = &roots;
  ZxValue *s = state.heap->items, axis = wa_get(r, opts, "axis");
  s[WT_AXIS] =
      axis.type == ZX_VOID ? zx_utf8(r, "block") : wa_enum(r, axis, "block inline x y");
  ZxValue node = wa_get(r, opts, view ? "subject" : "source");
  s[WT_NODE] = node.type != ZX_VOID ? wa_target(r, node)
               : view               ? zx_null()
                      : find_element(doc, standard_document(doc) ? "html" : "body", 0);
  ZxValue inset = view ? wa_get(r, opts, "inset") : zx_void();
  if (inset.type == ZX_ARRAY) {
    size_t n = inset.heap->length;
    if (n > 2) {
      wa_error(r);
    }
    for (size_t i = 0; i < n; i++) {
      char text[CSS_VALUE];
      om_text(r, inset.heap->items[i], text);
      s[WT_INSET_START + i] = wa_offset(r, text, 1);
    }
    if (n == 1) {
      s[WT_INSET_END] = s[WT_INSET_START];
    }
  } else if (inset.type != ZX_VOID) {
    char text[CSS_VALUE];
    om_text(r, inset, text);
    char *at = NULL, *a = strtok_r(text, " \t\r\n\f", &at),
         *b = strtok_r(NULL, " \t\r\n\f", &at);
    if (!a || strtok_r(NULL, " \t\r\n\f", &at)) {
      wa_error(r);
    }
    s[WT_INSET_START] = wa_offset(r, a, 1);
    s[WT_INSET_END] = b ? wa_offset(r, b, 1) : s[WT_INSET_START];
  }
  ZxValue obj = wa_object(r, doc, kind, state);
  r->roots = roots.parent;
  return obj;
}

typedef struct {
  double start, end, position, size;
} WaScrollRange;

static int wa_measure_scroll(ZxRuntime *r, ZxValue *s, WaScrollRange *range) {
  int own = !page.open;
  if (own) {
    page_open();
  }
  Node *source = wa_source(r, s);
  const LayoutBox *outer = source ? layout(r, source) : NULL;
  int ok = outer != NULL;
  if (outer) {
    char axis[64];
    member_name(s[WT_AXIS], axis);
    int horizontal = !strcmp(axis, "x") || !strcmp(axis, "inline");
    if (token_in("block inline", axis) &&
        style_is(r, source, "writing-mode",
                 "vertical-rl vertical-lr sideways-rl sideways-lr")) {
      horizontal = !horizontal;
    }
    double extent = client_size(r, source, horizontal);
    range->position = horizontal                   ? source->scroll_x
                      : element_in(source, "html") ? tree_root(source)->scroll_y
                                                   : source->scroll_y;
    range->start = 0;
    range->end = scroll_size(r, source, horizontal) - extent;
    range->size = 0;
    if (s[WA_KIND].number == WA_VIEW) {
      Node *subject = unwrap(s[WT_NODE]);
      const LayoutBox *box = box_of(subject);
      ok = box != NULL;
      if (box) {
        double pos = (horizontal ? box->x - outer->x - outer->border[LEFT]
                                 : box->y - outer->y - outer->border[TOP]) +
                     range->position;
        range->size = horizontal ? box->width : box->height;
        range->start = pos - extent + wa_distance(r, s[WT_INSET_END], extent, subject);
        range->end =
            pos + range->size - wa_distance(r, s[WT_INSET_START], extent, subject);
      }
    }
  }
  if (own) {
    page_close();
  }
  return ok;
}

static ZxValue wa_scroll_get(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  int op = (int)args[0].number;
  ZxValue *s = wa_data(r, args[1].heap->items[0], op < 2 ? WA_SCROLL : WA_VIEW);
  if (op == 0) {
    return s[WT_AXIS];
  }
  if (op == 1) {
    int own = !page.open;
    if (own) {
      page_open();
    }
    Node *source = wa_source(r, s);
    if (own) {
      page_close();
    }
    return handle(source);
  }
  if (op == 2) {
    return s[WT_NODE];
  }
  WaScrollRange range;
  return wa_measure_scroll(r, s, &range)
             ? om_unit(r, op == 3 ? range.start : range.end, OM_LENGTH)
             : zx_null();
}

static ZxValue wa_range(ZxRuntime *r, ZxValue input, int end) {
  if (input.type == ZX_VOID) {
    return zx_utf8(r, "normal");
  }
  ZxValue name = zx_void(), offset = zx_void();
  if (input.type == ZX_STRING) {
    char text[CSS_VALUE];
    om_text(r, input, text);
    char *at = NULL, *a = strtok_r(text, " \t\n\r", &at),
         *b = strtok_r(NULL, " \t\n\r", &at);
    if (!a || strtok_r(NULL, " \t\n\r", &at)) {
      wa_error(r);
    }
    if (!b && !strcmp(a, "normal")) {
      return zx_utf8(r, "normal");
    }
    if (b || isalpha((unsigned char)*a)) {
      name = zx_utf8(r, a);
    } else {
      b = a;
    }
    if (b) {
      offset = wa_offset(r, b, 0);
    }
  } else {
    name = wa_get(r, input, "rangeName");
    offset = wa_get(r, input, "offset");
    if (offset.type != ZX_VOID) {
      char text[CSS_VALUE];
      om_text(r, offset, text);
      offset = wa_offset(r, text, 0);
    }
  }
  if (name.type != ZX_VOID) {
    name = wa_enum(r, name, "cover contain entry exit entry-crossing exit-crossing");
  }
  if (offset.type == ZX_VOID) {
    offset = om_unit(r, end ? 100 : 0, OM_PERCENT);
  }
  ZxValue dict = own_fields(r);
  if (name.type != ZX_VOID) {
    put(r, dict, "rangeName", name);
  }
  put(r, dict, "offset", offset);
  return dict;
}

static double wa_boundary(ZxRuntime *r, ZxValue value, WaScrollRange range, int end,
                          Node *node) {
  double a = range.start, b = range.end;
  if (value.type != ZX_OBJECT) {
    return end ? b : a;
  }
  char name[64] = {0};
  ZxValue key = field(r, value, "rangeName");
  if (key.type == ZX_STRING) {
    member_name(key, name);
  }
  double first = fmin(a + range.size, b - range.size),
         last = fmax(a + range.size, b - range.size);
  if (!strcmp(name, "entry")) {
    b = first;
  }
  if (!strcmp(name, "exit")) {
    a = last;
  }
  if (!strcmp(name, "entry-crossing")) {
    b = a + range.size;
  }
  if (!strcmp(name, "exit-crossing")) {
    a = b - range.size;
  }
  if (!strcmp(name, "contain")) {
    a = first;
    b = last;
  }
  return a + wa_distance(r, field(r, value, "offset"), b - a, node);
}

static ZxValue wa_now(ZxRuntime *r, ZxValue timeline) {
  if (timeline.type == ZX_NULL) {
    return zx_null();
  }
  ZxValue *s = wa_data(r, timeline, WA_TIMELINE);
  if (s[WA_KIND].number != WA_DOCUMENT) {
    WaScrollRange range;
    if (!wa_measure_scroll(r, s, &range) || range.end <= range.start) {
      return zx_null();
    }
    return om_unit(r, 100 * (range.position - range.start) / (range.end - range.start),
                   OM_PERCENT);
  }
  return zx_number(unwrap(s[WA_DOC])->animation_time - s[WA_ORIGIN].number);
}

static ZxValue wa_clock_get(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  ZxValue self = args[1].heap->items[0];
  if (zx_truth(args[0])) {
    Node *doc = zx_userdata_data(self, &node_class);
    if (!doc || doc->html.type != HTML_DOCUMENT) {
      wa_error(r);
    }
    return doc->timeline;
  }
  return wa_now(r, self);
}

static double wa_ease(ZxRuntime *r, ZxValue easing, double progress, int before) {
  char *text = zx_to_utf8(r, easing);
  CssEasing parsed;
  int valid = css_easing_read(text, &parsed);
  free(text);
  if (!valid) {
    wa_error(r);
  }
  return css_easing_value(&parsed, progress, before);
}

/* Validate the complete dictionary before changing a live effect. */
static ZxValue wa_timing(ZxRuntime *r, ZxValue old, ZxValue opts) {
  const char *names[] = {"delay",      "endDelay", "fill",      "iterationStart",
                         "iterations", "duration", "direction", "easing"};
  ZxValue defaults[] = {zx_number(0),         zx_number(0),        zx_utf8(r, "auto"),
                        zx_number(0),         zx_number(1),        zx_utf8(r, "auto"),
                        zx_utf8(r, "normal"), zx_utf8(r, "linear")};
  ZxValue out = zx_object(r, NULL, NULL, 0);
  ZxRoots roots = {r->roots, &out, 1};
  r->roots = &roots;
  for (int i = 0; i < 8; i++) {
    ZxValue v = i == 5 && opts.type == ZX_NUMBER ? opts : wa_get(r, opts, names[i]);
    if (v.type == ZX_VOID) {
      v = old.type == ZX_OBJECT ? field(r, old, names[i]) : defaults[i];
    } else if (i == 2) {
      v = wa_enum(r, v, "none forwards backwards both auto");
    } else if (i == 6) {
      v = wa_enum(r, v, "normal reverse alternate alternate-reverse");
    } else if (i == 7) {
      v = zx_text(r, v);
      wa_ease(r, v, 0, 0);
    } else if (i == 5 && v.type == ZX_STRING) {
      v = wa_enum(r, v, "auto");
    } else {
      double d = webidl_number(r, v).number;
      if (isnan(d) || (i >= 3 && d < 0) || (!isfinite(d) && i != 4 && i != 5)) {
        wa_error(r);
      }
      v = zx_number(d);
    }
    put(r, out, names[i], v);
  }
  r->roots = roots.parent;
  return out;
}

/* Work in seconds internally, converting only at Web IDL boundaries. */
typedef struct {
  double duration, span, delay, end, iterations;
} WaInterval;

static WaInterval wa_interval(ZxRuntime *r, ZxValue timing) {
  ZxValue d = field(r, timing, "duration");
  double duration = d.type == ZX_NUMBER ? d.number / 1000 : 0,
         iterations = field(r, timing, "iterations").number,
         span = duration && iterations ? duration * iterations : 0,
         delay = field(r, timing, "delay").number / 1000;
  return (WaInterval){
      duration, span, delay,
      fmax(0, delay + span + field(r, timing, "endDelay").number / 1000), iterations};
}

static double wa_end(ZxRuntime *r, ZxValue *s) {
  if (s[WA_EFFECT_SLOT].type == ZX_NULL) {
    return 0;
  }
  return wa_interval(r, wa_data(r, s[WA_EFFECT_SLOT], WA_KEYFRAMES)[WE_TIMING]).end *
         1000;
}

static int wa_scroll_driven(ZxRuntime *r, ZxValue *s) {
  return s[WA_CLOCK].type != ZX_NULL &&
         wa_data(r, s[WA_CLOCK], WA_TIMELINE)[WA_KIND].number != WA_DOCUMENT;
}

static ZxValue wa_scroll_fraction(ZxRuntime *r, ZxValue *s) {
  ZxValue *clock = wa_data(r, s[WA_CLOCK], WA_SCROLL);
  WaScrollRange range;
  if (!wa_measure_scroll(r, clock, &range)) {
    return zx_null();
  }
  Node *node = unwrap(clock[WT_NODE]);
  double start = wa_boundary(r, s[WA_RANGE_START], range, 0, node),
         end = wa_boundary(r, s[WA_RANGE_END], range, 1, node);
  if (start == end) {
    return zx_null();
  }
  return zx_number((range.position - start) / (end - start));
}

static ZxValue wa_time(ZxRuntime *r, ZxValue *s) {
  if (s[WA_STATE].number == WA_RUNNING && wa_scroll_driven(r, s)) {
    ZxValue fraction = wa_scroll_fraction(r, s);
    return fraction.type == ZX_NUMBER ? om_unit(r, 100 * fraction.number, OM_PERCENT)
                                      : zx_null();
  }
  if (s[WA_STATE].number == WA_RUNNING && s[WA_START].type == ZX_NUMBER &&
      s[WA_CLOCK].type != ZX_NULL && s[WA_RATE].number) {
    return zx_number((wa_now(r, s[WA_CLOCK]).number - s[WA_START].number) *
                     s[WA_RATE].number);
  }
  return s[WA_TIME];
}

static ZxValue wa_progress(ZxRuntime *r, ZxValue timing, WaInterval t, ZxValue local,
                           ZxValue *iteration, int commit) {
  *iteration = zx_null();
  if (om_kind(r, local) == OM_UNIT) {
    double fraction = om_require(r, local, OM_UNIT)[OM_VALUE].number / 100;
    if (!t.duration && field(r, timing, "duration").type == ZX_STRING) {
      t.duration = 1;
      t.span = t.iterations;
      t.end = t.span + t.delay;
    }
    local = zx_number(1000 * t.end * fraction);
  }
  if (local.type != ZX_NUMBER) {
    return zx_null();
  }
  char fill[64], direction[64];
  member_name(field(r, timing, "fill"), fill);
  member_name(field(r, timing, "direction"), direction);
  double time = local.number / 1000;
  int before = time < fmax(0, fmin(t.delay, t.end)),
      after = time >= fmax(0, fmin(t.delay + t.span, t.end));
  if (!commit && ((before && !token_in("backwards both", fill)) ||
                  (after && !token_in("forwards both", fill)))) {
    return zx_null();
  }
  double active = fmax(0, fmin(time - t.delay, t.span));
  double overall =
      field(r, timing, "iterationStart").number + (t.duration ? active / t.duration
                                                   : before   ? 0
                                                              : t.iterations);
  double index = floor(overall), fraction = overall - index;
  if (!fraction && active == t.span && t.iterations > 0 && !before) {
    fraction = 1;
    index--;
  }
  *iteration = zx_number(index);
  int odd = fmod(index, 2) == 1;
  if (!strcmp(direction, "reverse") || (!strcmp(direction, "alternate") && odd) ||
      (!strcmp(direction, "alternate-reverse") && !odd)) {
    fraction = 1 - fraction;
  }
  return zx_number(wa_ease(r, field(r, timing, "easing"), fraction, before));
}

static ZxValue wa_computed(ZxRuntime *r, ZxValue *e) {
  ZxValue t = clone_value(r, e[WE_TIMING]);
  WaInterval interval = wa_interval(r, t);
  ZxValue local = e[WE_OWNER].type == ZX_NULL
                      ? zx_null()
                      : wa_time(r, wa_data(r, e[WE_OWNER], WA_ANIMATION)),
          iteration;
  ZxValue progress = wa_progress(r, t, interval, local, &iteration, 0);
  put(r, t, "duration", zx_number(interval.duration * 1000));
  put(r, t, "activeDuration", zx_number(interval.span * 1000));
  put(r, t, "endTime", zx_number(interval.end * 1000));
  put(r, t, "localTime", local);
  put(r, t, "currentIteration", iteration);
  put(r, t, "progress", progress);
  if (zx_same_value(field(r, t, "fill"), zx_utf8(r, "auto"))) {
    put(r, t, "fill", zx_utf8(r, "none"));
  }
  return t;
}

static ZxValue wa_keys(ZxRuntime *r, ZxValue o) {
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_KEYS), &o, 1);
}

static int wa_meta(const char *key) {
  return token_in("offset easing composite computedOffset", key);
}

static ZxValue wa_frame(ZxRuntime *r, double offset) {
  ZxValue o = zx_object(r, NULL, NULL, 0);
  put(r, o, "offset", zx_null());
  put(r, o, "computedOffset", zx_number(offset));
  put(r, o, "composite", zx_utf8(r, "auto"));
  put(r, o, "easing", zx_utf8(r, "linear"));
  return o;
}

static void wa_frame_member(ZxRuntime *r, ZxValue frame, const char *name,
                            ZxValue value) {
  if (value.type == ZX_VOID) {
    return;
  }
  if (!strcmp(name, "offset")) {
    if (value.type != ZX_NULL) {
      double d = wa_number(r, value);
      if (d < 0 || d > 1) {
        wa_error(r);
      }
      value = zx_number(d);
    }
  } else if (!strcmp(name, "composite")) {
    value = wa_enum(r, value, "add accumulate replace auto");
  } else if (!strcmp(name, "easing")) {
    value = zx_text(r, value);
    wa_ease(r, value, 0, 0);
  } else {
    char key[128];
    property_name(name, key);
    if (!known_property(key) || !strcmp(name, "computedOffset")) {
      return;
    }
    value = zx_text(r, value);
  }
  put(r, frame, name, value);
}

/* Merge property-indexed sequences at their distributed offsets. */
static ZxValue wa_frame_at(ZxRuntime *r, ZxValue frames, double offset) {
  size_t at = 0;
  while (at < frames.heap->length) {
    ZxValue f = frames.heap->items[at];
    double pos = field(r, f, "computedOffset").number;
    if (pos == offset) {
      return f;
    }
    if (pos > offset) {
      break;
    }
    at++;
  }
  ZxValue f = wa_frame(r, offset);
  push(r, frames, f);
  ZxValue *a = frames.heap->items;
  memmove(a + at + 1, a + at, (frames.heap->length - at - 1) * sizeof *a);
  a[at] = f;
  return f;
}

static void wa_indexed(ZxRuntime *r, ZxValue frames, ZxValue input) {
  ZxValue keys = wa_keys(r, input);
  ZxRoots roots = {r->roots, &keys, 1};
  r->roots = &roots;
  for (size_t i = 0; i < keys.heap->length; i++) {
    char name[64], key[128];
    member_name(keys.heap->items[i], name);
    property_name(name, key);
    if (wa_meta(name) || !known_property(key)) {
      continue;
    }
    ZxValue values = field(r, input, name);
    size_t n = values.type == ZX_ARRAY ? values.heap->length : 1;
    for (size_t j = 0; j < n; j++) {
      ZxValue f = wa_frame_at(r, frames, n == 1 ? 1 : (double)j / (n - 1));
      wa_frame_member(r, f, name,
                      values.type == ZX_ARRAY ? values.heap->items[j] : values);
    }
  }
  const char *meta[] = {"offset", "easing", "composite"};
  for (int i = 0; i < 3; i++) {
    ZxValue v = field(r, input, meta[i]);
    size_t n = v.type == ZX_ARRAY ? v.heap->length : 1;
    for (size_t j = 0; n && j < frames.heap->length && (i || j < n); j++) {
      wa_frame_member(r, frames.heap->items[j], meta[i],
                      v.type == ZX_ARRAY ? v.heap->items[j % n] : v);
    }
  }
  r->roots = roots.parent;
}

static ZxValue wa_frames(ZxRuntime *r, ZxValue input) {
  ZxValue frames = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &frames, 1};
  r->roots = &roots;
  if (input.type == ZX_ARRAY) {
    for (size_t i = 0; i < input.heap->length; i++) {
      ZxValue item = input.heap->items[i], f = wa_frame(r, 0);
      push(r, frames, f);
      if (item.type == ZX_NULL || item.type == ZX_VOID) {
        continue;
      }
      if (!webidl_object(item)) {
        wa_error(r);
      }
      ZxValue keys = wa_keys(r, item);
      ZxRoots keep = {r->roots, &keys, 1};
      r->roots = &keep;
      for (size_t j = 0; j < keys.heap->length; j++) {
        char name[64];
        member_name(keys.heap->items[j], name);
        wa_frame_member(r, f, name, field(r, item, name));
      }
      r->roots = keep.parent;
    }
  } else if (webidl_object(input)) {
    wa_indexed(r, frames, input);
  } else if (input.type != ZX_NULL && input.type != ZX_VOID) {
    wa_error(r);
  }
  size_t n = frames.heap->length, last = 0;
  double previous = 0;
  for (size_t i = 0; i < n; i++) {
    ZxValue frame = frames.heap->items[i], value = field(r, frame, "offset");
    if (value.type == ZX_NULL && i && i + 1 < n) {
      continue;
    }
    double offset = value.type == ZX_NULL ? (i + 1 == n ? 1 : 0) : value.number;
    if (offset < previous) {
      wa_error(r);
    }
    put(r, frame, "computedOffset", zx_number(offset));
    for (size_t j = last + 1; j < i; j++) {
      put(r, frames.heap->items[j], "computedOffset",
          zx_number(previous + (offset - previous) * (j - last) / (i - last)));
    }
    last = i;
    previous = offset;
  }
  r->roots = roots.parent;
  return frames;
}

static ZxValue wa_target(ZxRuntime *r, ZxValue v) {
  Node *node = zx_userdata_data(v, &node_class);
  if (v.type != ZX_NULL && (!node || node->html.type != HTML_ELEMENT)) {
    wa_error(r);
  }
  return v;
}

static ZxValue wa_pseudo(ZxRuntime *r, ZxValue v) {
  if (v.type == ZX_NULL) {
    return v;
  }
  v = zx_text(r, v);
  if (v.heap->length < 3 || v.heap->text[0] != ':' || v.heap->text[1] != ':') {
    throw_dom_exception(r, "SyntaxError", "Expected a pseudo-element");
  }
  return v;
}

static ZxValue wa_effect(ZxRuntime *r, Node *doc, ZxValue target, ZxValue frames,
                         ZxValue options) {
  ZxValue state = zx_array(r, NULL, WE_COUNT);
  ZxRoots roots = {r->roots, &state, 1};
  r->roots = &roots;
  ZxValue *e = state.heap->items;
  e[WE_TARGET] = wa_target(r, target);
  e[WE_TIMING] = wa_timing(r, zx_void(), options);
  e[WE_FRAMES] = wa_frames(r, frames);
  ZxValue composite = wa_get(r, options, "composite"),
          pseudo = wa_get(r, options, "pseudoElement");
  e[WE_COMPOSITE] = composite.type == ZX_VOID
                        ? zx_utf8(r, "replace")
                        : wa_enum(r, composite, "replace add accumulate");
  e[WE_PSEUDO] = pseudo.type == ZX_VOID ? zx_null() : wa_pseudo(r, pseudo);
  e[WE_OWNER] = zx_null();
  ZxValue obj = wa_object(r, doc, WA_KEYFRAMES, state);
  r->roots = roots.parent;
  return obj;
}

static ZxValue wa_effect_property(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)fn;
  (void)count;
  int slot = (int)args[0].number;
  ZxValue *a = args[1].heap->items, *e = wa_data(r, a[0], WA_KEYFRAMES);
  if (args[1].heap->length > 1) {
    e[slot] = slot == WE_TARGET   ? wa_target(r, a[1])
              : slot == WE_PSEUDO ? wa_pseudo(r, a[1])
                                  : wa_enum(r, a[1], "replace add accumulate");
  }
  return e[slot];
}

static ZxValue wa_effect_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  (void)count;
  char op[64];
  member_name(args[0], op);
  ZxValue *a = args[1].heap->items, *e = wa_data(r, a[0], WA_KEYFRAMES),
          v = args[1].heap->length > 1 ? a[1] : zx_void();
  if (!strcmp(op, "getTiming")) {
    return clone_value(r, e[WE_TIMING]);
  }
  if (!strcmp(op, "getComputedTiming")) {
    return wa_computed(r, e);
  }
  if (!strcmp(op, "getKeyframes")) {
    return clone_value(r, e[WE_FRAMES]);
  }
  if (!strcmp(op, "setKeyframes")) {
    e[WE_FRAMES] = wa_frames(r, v);
  } else {
    e[WE_TIMING] = wa_timing(r, e[WE_TIMING], v);
  }
  return zx_void();
}

/* Interpolate matching numeric CSS units between the surrounding keyframes.
 * Other values switch discretely at the middle of the eased segment. */
static ZxValue wa_sample(ZxRuntime *r, ZxValue *e, const char *name, double progress) {
  ZxValue frames = e[WE_FRAMES], from = zx_void(), to = zx_void(), ease = zx_void();
  double start = 0, end = 1;
  for (size_t i = 0; i < frames.heap->length; i++) {
    ZxValue frame = frames.heap->items[i], value = field(r, frame, name);
    if (value.type != ZX_STRING) {
      continue;
    }
    double at = field(r, frame, "computedOffset").number;
    if (at <= progress) {
      from = value;
      start = at;
      ease = field(r, frame, "easing");
    } else {
      to = value;
      end = at;
      break;
    }
  }
  if (from.type == ZX_VOID) {
    return to;
  }
  if (to.type == ZX_VOID || end <= start) {
    return from;
  }
  double p = wa_ease(r, ease, (progress - start) / (end - start), 0);
  char a[CSS_VALUE], b[CSS_VALUE], *u, *v;
  om_text(r, from, a);
  om_text(r, to, b);
  double x = strtod(a, &u), y = strtod(b, &v);
  if (u == a || v == b || strcmp(u, v) || !isfinite(x) || !isfinite(y)) {
    return p < .5 ? from : to;
  }
  double result = x + (y - x) * p;
  if (!strcmp(name, "opacity")) {
    result = fmax(0, fmin(1, result));
  }
  char number[64];
  snprintf(number, sizeof number, "%.8g", result);
  return zx_join_strings(r, zx_utf8(r, number), zx_utf8(r, u));
}

static ZxValue wa_sample_time(ZxRuntime *r, ZxValue *s, ZxValue *e, int commit) {
  ZxValue t = e[WE_TIMING], iteration;
  return wa_progress(r, t, wa_interval(r, t), wa_time(r, s), &iteration, commit);
}

static int animation_style(ZxRuntime *r, Node *node, const char *pseudo,
                           const char *key, char value[CSS_VALUE]) {
  ZxValue doc = tree_document(node);
  if (doc.type != ZX_USERDATA) {
    return 0;
  }
  ZxValue list = unwrap(doc)->animations;
  if (list.type != ZX_ARRAY || !list.heap->length) {
    return 0;
  }
  char name[64];
  member_of(key, name);
  for (size_t i = list.heap->length; i; i--) {
    ZxValue *s = wa_data(r, list.heap->items[i - 1], WA_ANIMATION);
    if (s[WA_EFFECT_SLOT].type == ZX_NULL) {
      continue;
    }
    ZxValue *e = wa_data(r, s[WA_EFFECT_SLOT], WA_KEYFRAMES);
    if (!zx_same_value(node->self, e[WE_TARGET])) {
      continue;
    }
    if (e[WE_PSEUDO].type == ZX_NULL
            ? (pseudo && *pseudo)
            : !zx_same_value(e[WE_PSEUDO], zx_utf8(r, pseudo ? pseudo : ""))) {
      continue;
    }
    ZxValue p = wa_sample_time(r, s, e, 0);
    if (p.type == ZX_NULL) {
      continue;
    }
    ZxValue result = wa_sample(r, e, name, p.number);
    if (result.type == ZX_STRING) {
      om_text(r, result, value);
      return 1;
    }
  }
  return 0;
}

static void wa_commit(ZxRuntime *r, ZxValue *s) {
  if (s[WA_EFFECT_SLOT].type == ZX_NULL) {
    return;
  }
  ZxValue *e = wa_data(r, s[WA_EFFECT_SLOT], WA_KEYFRAMES);
  if (e[WE_TARGET].type == ZX_NULL || e[WE_PSEUDO].type != ZX_NULL) {
    throw_dom_exception(r, "NoModificationAllowedError",
                        "Animation has no writable target");
  }
  ZxValue p = wa_sample_time(r, s, e, 1);
  if (p.type != ZX_NUMBER) {
    return;
  }
  ZxValue frames = e[WE_FRAMES], style = field(r, e[WE_TARGET], "style"),
          done = own_fields(r);
  ZxRoots roots = {r->roots, &done, 1};
  r->roots = &roots;
  for (size_t i = 0; i < frames.heap->length; i++) {
    ZxValue keys = wa_keys(r, frames.heap->items[i]);
    ZxRoots keep = {r->roots, &keys, 1};
    r->roots = &keep;
    for (size_t j = 0; j < keys.heap->length; j++) {
      char name[64], key[128];
      member_name(keys.heap->items[j], name);
      if (wa_meta(name) || zx_truth(field(r, done, name))) {
        continue;
      }
      put(r, done, name, zx_boolean(1));
      property_name(name, key);
      write_style(r, style, key, wa_sample(r, e, name, p.number), 0);
    }
    r->roots = keep.parent;
  }
  r->roots = roots.parent;
}

static void wa_track(ZxRuntime *r, ZxValue self, ZxValue *s, int active) {
  Node *doc = unwrap(s[WA_DOC]);
  ZxValue list = doc->animations;
  for (size_t i = 0; i < list.heap->length; i++) {
    if (zx_same_value(list.heap->items[i], self)) {
      if (!active) {
        remove_index(list, i);
      }
      return;
    }
  }
  if (active) {
    push(r, list, self);
  }
}

static void wa_attach(ZxRuntime *r, ZxValue self, ZxValue *s, ZxValue effect) {
  ZxValue *e = effect.type == ZX_NULL ? NULL : wa_data(r, effect, WA_KEYFRAMES);
  if (s[WA_EFFECT_SLOT].type != ZX_NULL) {
    wa_data(r, s[WA_EFFECT_SLOT], WA_KEYFRAMES)[WE_OWNER] = zx_null();
  }
  if (e) {
    if (e[WE_OWNER].type != ZX_NULL) {
      wa_data(r, e[WE_OWNER], WA_ANIMATION)[WA_EFFECT_SLOT] = zx_null();
    }
    e[WE_OWNER] = self;
  }
  s[WA_EFFECT_SLOT] = effect;
}

static ZxValue wa_new(ZxRuntime *r, Node *doc, ZxValue effect, ZxValue timeline,
                      int kind) {
  if (timeline.type == ZX_VOID) {
    timeline = doc->timeline;
  } else if (timeline.type != ZX_NULL) {
    wa_data(r, timeline, WA_TIMELINE);
  }
  ZxValue live[] = {zx_array(r, NULL, WA_COUNT), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  ZxValue *s = live[0].heap->items;
  live[1] = wa_object(r, doc, kind, live[0]);
  s[WA_EFFECT_SLOT] = s[WA_TIME] = s[WA_START] = s[WA_ONFINISH] = s[WA_ONCANCEL] =
      s[WA_ONREMOVE] = zx_null();
  s[WA_CLOCK] = timeline;
  s[WA_RANGE_START] = s[WA_RANGE_END] = zx_utf8(r, "normal");
  s[WA_ID] = zx_utf8(r, "");
  s[WA_RATE] = zx_number(1);
  s[WA_STATE] = zx_number(WA_IDLE);
  s[WA_PENDING] = zx_boolean(0);
  s[WA_REPLACE] = zx_utf8(r, "active");
  wa_attach(r, live[1], s, effect.type == ZX_VOID ? zx_null() : effect);
  r->roots = roots.parent;
  return live[1];
}

static void wa_event(ZxRuntime *r, ZxValue self, ZxValue *s, const char *type) {
  ZxValue event = new_event(r, "AnimationPlaybackEvent", type);
  set_part(r, event, "currentTime", wa_time(r, s));
  set_part(r, event, "timelineTime", wa_now(r, s[WA_CLOCK]));
  queue_event(r, self, event);
}

static void wa_ready(ZxRuntime *r, ZxValue self, ZxValue *s) {
  s[WA_PENDING] = zx_boolean(0);
  if (s[WA_READY].type != ZX_VOID) {
    zx_promise_resolve(r, s[WA_READY], self);
  }
}

static void wa_finish(ZxRuntime *r, ZxValue self, ZxValue *s) {
  double end = wa_end(r, s), rate = s[WA_RATE].number;
  if (!rate || (rate > 0 && !isfinite(end))) {
    throw_dom_exception(r, "InvalidStateError", "No finite finish time");
  }
  int changed = s[WA_STATE].number != WA_DONE;
  s[WA_TIME] = zx_number(rate < 0 ? 0 : end);
  s[WA_STATE] = zx_number(WA_DONE);
  wa_ready(r, self, s);
  wa_track(r, self, s, 1);
  if (changed) {
    if (s[WA_FINISHED].type != ZX_VOID) {
      zx_promise_resolve(r, s[WA_FINISHED], self);
    }
    wa_event(r, self, s, "finish");
  }
}

static ZxValue wa_tick(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static void wa_schedule(ZxRuntime *r, Node *doc) {
  if (doc->animation_queued) {
    return;
  }
  doc->animation_queued = 1;
  document_task(r, doc->self, zx_native_closure(r, wa_tick, &doc->self, 1),
                zx_array(r, NULL, 0), 1000. / 60, 0, 1);
}

static void wa_align(ZxRuntime *r, ZxValue *s) {
  ZxValue now = wa_now(r, s[WA_CLOCK]);
  s[WA_START] =
      now.type == ZX_NUMBER && s[WA_TIME].type == ZX_NUMBER && s[WA_RATE].number
          ? zx_number(now.number - s[WA_TIME].number / s[WA_RATE].number)
          : zx_null();
}

static ZxValue wa_tick(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  Node *doc = unwrap(fn.heap->items[0]);
  doc->animation_queued = 0;
  ZxValue list = doc->animations;
  for (size_t i = 0; i < list.heap->length; i++) {
    ZxValue self = list.heap->items[i], *s = wa_data(r, self, WA_ANIMATION);
    if (zx_truth(s[WA_PENDING])) {
      if (s[WA_STATE].number == WA_RUNNING) {
        wa_align(r, s);
      }
      wa_ready(r, self, s);
    }
    if (s[WA_STATE].number != WA_RUNNING || !s[WA_RATE].number ||
        s[WA_CLOCK].type == ZX_NULL) {
      continue;
    }
    if (wa_scroll_driven(r, s)) {
      continue;
    }
    double time = wa_time(r, s).number;
    if (s[WA_RATE].number > 0 ? time >= wa_end(r, s) : time <= 0) {
      wa_finish(r, self, s);
    } else {
      wa_schedule(r, doc);
    }
  }
  return zx_void();
}

static void wa_play(ZxRuntime *r, ZxValue self, ZxValue *s, int pause) {
  double rate = s[WA_RATE].number, end = wa_end(r, s);
  ZxValue time = wa_time(r, s);
  if (time.type == ZX_NULL ||
      (!pause && (rate < 0 ? (time.number <= 0 || time.number > end)
                           : (time.number < 0 || time.number >= end)))) {
    if (rate < 0 && !isfinite(end)) {
      throw_dom_exception(r, "InvalidStateError", "No finite start time");
    }
    time = zx_number(rate < 0 ? end : 0);
  }
  if (s[WA_STATE].number == WA_DONE) {
    s[WA_FINISHED] = zx_void();
  }
  if (!zx_truth(s[WA_PENDING])) {
    s[WA_READY] = zx_void();
  }
  s[WA_STATE] = zx_number(pause ? WA_PAUSED : WA_RUNNING);
  s[WA_TIME] = time;
  s[WA_START] = zx_null();
  s[WA_PENDING] = zx_boolean(1);
  wa_track(r, self, s, 1);
  wa_schedule(r, unwrap(s[WA_DOC]));
}

static void wa_rate(ZxRuntime *r, ZxValue *s, double rate) {
  s[WA_TIME] = wa_time(r, s);
  s[WA_RATE] = zx_number(rate);
  if (s[WA_STATE].number == WA_RUNNING && !zx_truth(s[WA_PENDING])) {
    wa_align(r, s);
    wa_schedule(r, unwrap(s[WA_DOC]));
  }
}

static void wa_cancel(ZxRuntime *r, ZxValue self, ZxValue *s) {
  int active = s[WA_STATE].number != WA_IDLE;
  if (active) {
    ZxValue err = dom_error(r, "AbortError", "Animation cancelled");
    if (s[WA_FINISHED].type != ZX_VOID) {
      zx_promise_reject(r, s[WA_FINISHED], err);
    }
    if (zx_truth(s[WA_PENDING]) && s[WA_READY].type != ZX_VOID) {
      zx_promise_reject(r, s[WA_READY], err);
    }
  }
  s[WA_STATE] = zx_number(WA_IDLE);
  s[WA_START] = s[WA_TIME] = zx_null();
  s[WA_PENDING] = zx_boolean(0);
  s[WA_READY] = s[WA_FINISHED] = zx_void();
  wa_track(r, self, s, 0);
  if (active) {
    wa_event(r, self, s, "cancel");
  }
}

static ZxValue wa_method(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  char op[64];
  member_name(args[0], op);
  ZxValue self = args[1].heap->items[0], *s = wa_data(r, self, WA_ANIMATION);
  if (!strcmp(op, "finish")) {
    wa_finish(r, self, s);
  } else if (!strcmp(op, "cancel")) {
    wa_cancel(r, self, s);
  } else if (!strcmp(op, "persist")) {
    s[WA_REPLACE] = zx_utf8(r, "persisted");
  } else if (!strcmp(op, "commitStyles")) {
    wa_commit(r, s);
  } else if (!strcmp(op, "updatePlaybackRate")) {
    if (args[1].heap->length < 2) {
      wa_error(r);
    }
    wa_rate(r, s, wa_number(r, args[1].heap->items[1]));
  } else {
    if (!strcmp(op, "reverse")) {
      if (s[WA_CLOCK].type == ZX_NULL) {
        throw_dom_exception(r, "InvalidStateError", "Animation has no timeline");
      }
      wa_rate(r, s, -s[WA_RATE].number);
    }
    wa_play(r, self, s, !strcmp(op, "pause"));
  }
  return zx_void();
}

static ZxValue wa_property(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  (void)count;
  int slot = (int)args[0].number;
  ZxValue self = args[1].heap->items[0], *s = wa_data(r, self, WA_ANIMATION);
  if (args[1].heap->length > 1) {
    ZxValue v = args[1].heap->items[1];
    switch (slot) {
    case WA_RANGE_START:
    case WA_RANGE_END:
      s[slot] = wa_range(r, v, slot == WA_RANGE_END);
      break;
    case WA_ID:
      s[slot] = zx_text(r, v);
      break;
    case WA_EFFECT_SLOT:
      wa_attach(r, self, s, v);
      break;
    case WA_CLOCK:
      if (v.type != ZX_NULL) {
        wa_data(r, v, WA_TIMELINE);
      }
      s[WA_TIME] = wa_time(r, s);
      s[slot] = v;
      if (s[WA_STATE].number == WA_RUNNING) {
        wa_align(r, s);
        wa_schedule(r, unwrap(s[WA_DOC]));
      }
      break;
    case WA_TIME:
      if (v.type == ZX_NULL) {
        if (wa_time(r, s).type != ZX_NULL) {
          wa_error(r);
        }
        break;
      }
      s[slot] = zx_number(wa_number(r, v));
      if (s[WA_STATE].number == WA_DONE) {
        s[WA_FINISHED] = zx_void();
      }
      if (s[WA_STATE].number != WA_RUNNING) {
        s[WA_STATE] = zx_number(WA_PAUSED);
      } else if (!zx_truth(s[WA_PENDING])) {
        wa_align(r, s);
      }
      wa_track(r, self, s, 1);
      break;
    case WA_START: {
      ZxValue time = wa_time(r, s);
      s[slot] = v.type == ZX_NULL ? zx_null() : zx_number(wa_number(r, v));
      s[WA_TIME] = time;
      if (v.type != ZX_NULL) {
        s[WA_STATE] = zx_number(WA_RUNNING);
        wa_track(r, self, s, 1);
        wa_schedule(r, unwrap(s[WA_DOC]));
      } else {
        s[WA_STATE] = zx_number(time.type == ZX_NULL ? WA_IDLE : WA_PAUSED);
      }
      wa_ready(r, self, s);
      break;
    }
    case WA_RATE:
      wa_rate(r, s, wa_number(r, v));
      break;
    default:
      s[slot] = handler_value(v);
      break;
    }
    return zx_void();
  }
  if (slot == WA_TIME) {
    return wa_time(r, s);
  }
  if (slot == WA_STATE) {
    return zx_utf8(r, wa_states[(int)s[WA_STATE].number]);
  }
  if ((slot == WA_READY || slot == WA_FINISHED) && s[slot].type == ZX_VOID) {
    s[slot] = navigation_promise(r);
    if (slot == WA_READY ? !zx_truth(s[WA_PENDING]) : s[WA_STATE].number == WA_DONE) {
      zx_promise_resolve(r, s[slot], self);
    }
  }
  return s[slot];
}

/* Materialize CSS effects from the same declarations and keyframe rules
 * used by the style objects. Cancellation keeps the matched animation name
 * until the declaration changes, so a read cannot restart a cancelled effect. */
static ZxValue wa_css_frames(ZxRuntime *r, Node *root, ZxValue name) {
  ZxValue live[] = {tree_sheets(r, root), zx_void()};
  ZxRoots keep = {r->roots, live, 2};
  r->roots = &keep;
  ZxValue match = zx_void();
  for (int pass = 0; pass < 2; pass++) {
    ZxValue sheets = pass ? root->adopted : live[0];
    if (sheets.type != ZX_ARRAY) {
      continue;
    }
    for (size_t i = 0; i < sheets.heap->length; i++) {
      ZxValue sheet = sheets.heap->items[i];
      if (list_class(sheet) != CSS_SHEET) {
        continue;
      }
      char *css = sheet_css(r, sheet, root);
      if (!css) {
        continue;
      }
      free(css);
      ZxValue rules = list_state(sheet_rules(r, sheet))[LIST_ITEMS];
      for (size_t j = 0; j < rules.heap->length; j++) {
        ZxValue rule = rules.heap->items[j];
        if (list_class(rule) == KEYFRAMES_RULE &&
            zx_same_value(name, rule_member(r, rule, "name"))) {
          match = rule;
        }
      }
    }
  }
  if (match.type != ZX_VOID) {
    live[1] = zx_array(r, NULL, 0);
    ZxValue frames = rule_items(match);
    for (size_t i = 0; i < frames.heap->length; i++) {
      ZxValue rule = frames.heap->items[i];
      char keys[CSS_VALUE];
      om_text(r, list_state(rule)[RULE_HEAD], keys);
      Declarations list = {0};
      rule_declarations(r, rule, &list);
      size_t count = list_length(keys);
      for (size_t j = 0; j < count; j++) {
        char selector[CSS_VALUE];
        list_entry(keys, j, selector);
        double offset = !strcmp(selector, "from") ? 0
                        : !strcmp(selector, "to") ? 1
                                                  : ascii_strtod(selector, NULL) / 100;
        if (!(offset >= 0 && offset <= 1)) {
          continue;
        }
        ZxValue frame = wa_frame_at(r, live[1], offset);
        put(r, frame, "offset", zx_number(offset));
        for (size_t k = 0; k < list.count; k++) {
          const Declaration *d = &list.items[k];
          if (d->important) {
            continue;
          }
          char key[64];
          member_of(d->name, key);
          put(r, frame, !strcmp(d->name, "animation-timing-function") ? "easing" : key,
              zx_utf8(r, d->value));
        }
      }
      declarations_free(&list);
    }
  }
  r->roots = keep.parent;
  return live[1];
}

static double wa_css_time(const char *v) {
  char *end;
  double n = ascii_strtod(v, &end);
  return !strcmp(end, "ms") ? n : !strcmp(end, "s") ? n * 1000 : 0;
}

static void wa_css_play(ZxRuntime *r, Node *node, int kind, ZxValue name,
                        ZxValue frames, size_t index) {
  int css = kind == WA_CSS;
  char text[CSS_VALUE], value[CSS_VALUE];
  Node *doc = tree_root(node);
  if (doc->html.type != HTML_DOCUMENT) {
    return;
  }
  ZxValue live[] = {frames, name, zx_void(), zx_void(), zx_void()};
  ZxRoots keep = {r->roots, live, 5};
  r->roots = &keep;
  live[2] = own_fields(r);
  const char *properties[] = {"duration",  "delay",     "timing-function",
                              "direction", "fill-mode", "iteration-count",
                              "play-state"};
  const char *options[] = {"duration",  "delay", "easing",
                           "direction", "fill",  "iterations"};
  int pause = 0;
  for (int i = 0; i < (css ? 7 : 3); i++) {
    char prop[64];
    snprintf(prop, sizeof prop, "%s-%s", css ? "animation" : "transition",
             properties[i]);
    style_value(r, node, prop, text);
    list_entry(text, index, value);
    if (i == 6) {
      pause = !strcmp(value, "paused");
    } else if (i < 2) {
      put(r, live[2], options[i], zx_number(wa_css_time(value)));
    } else if (i == 5) {
      put(r, live[2], options[i],
          zx_number(!strcmp(value, "infinite") ? INFINITY : ascii_strtod(value, NULL)));
    } else {
      put(r, live[2], options[i], zx_utf8(r, value));
    }
  }
  double duration = field(r, live[2], "duration").number,
         delay = field(r, live[2], "delay").number;
  if (css || duration + delay > 0) {
    if (!css) {
      put(r, live[2], "fill", zx_utf8(r, "backwards"));
    }
    live[3] = wa_effect(r, doc, node->self, frames, live[2]);
    live[4] = wa_new(r, doc, live[3], doc->timeline, kind);
    ZxValue *s = wa_data(r, live[4], WA_ANIMATION);
    s[WA_CSS_NAME] = name;
    wa_play(r, live[4], s, pause);
  }
  r->roots = keep.parent;
}

static void wa_css_remove(ZxRuntime *r, Node *node, int kind, ZxValue name) {
  ZxValue list = tree_root(node)->animations;
  if (list.type != ZX_ARRAY) {
    return;
  }
  for (size_t i = list.heap->length; i; i--) {
    ZxValue self = list.heap->items[i - 1], *s = wa_data(r, self, WA_ANIMATION);
    if (s[WA_KIND].number != kind || s[WA_EFFECT_SLOT].type == ZX_NULL ||
        (name.type != ZX_VOID && !zx_same_value(name, s[WA_CSS_NAME]))) {
      continue;
    }
    ZxValue *e = wa_data(r, s[WA_EFFECT_SLOT], WA_KEYFRAMES);
    if (zx_same_value(node->self, e[WE_TARGET])) {
      wa_cancel(r, self, s);
    }
  }
}

static void wa_css_update(ZxRuntime *r, Node *node) {
  if (node->html.type != HTML_ELEMENT || !in_page(node)) {
    return;
  }
  node->style_observed = 1;
  char names[CSS_VALUE];
  style_value(r, node, "animation-name", names);
  int none = !strcmp(names, "none") || !*names;
  if (none && node->css_animation.type == ZX_VOID) {
    return;
  }
  ZxValue current = none ? zx_void() : zx_utf8(r, names);
  if (zx_same_value(node->css_animation, current)) {
    return;
  }
  if (node->css_animation.type != ZX_VOID) {
    wa_css_remove(r, node, WA_CSS, zx_void());
  }
  node->css_animation = current;
  if (none) {
    return;
  }
  int matched = 0;
  size_t n = list_length(names);
  for (size_t i = 0; i < n; i++) {
    char name[CSS_VALUE];
    list_entry(names, i, name);
    if (!strcmp(name, "none")) {
      continue;
    }
    ZxValue key = zx_utf8(r, name);
    ZxRoots keep = {r->roots, &key, 1};
    r->roots = &keep;
    ZxValue frames = wa_css_frames(r, tree_root(node), key);
    if (frames.type == ZX_ARRAY) {
      matched = 1;
      wa_css_play(r, node, WA_CSS, key, frames, i);
    }
    r->roots = keep.parent;
  }
  if (!matched) {
    node->css_animation = zx_void();
  }
}

static void wa_transition(ZxRuntime *r, Node *node, const char *key,
                          const char *before) {
  char properties[CSS_VALUE], after[CSS_VALUE];
  page_open();
  style_value(r, node, "transition-property", properties);
  size_t n = list_length(properties);
  for (size_t i = n; i; i--) {
    char name[CSS_VALUE];
    list_entry(properties, i - 1, name);
    if (strcmp(name, "all") && strcmp(name, key)) {
      continue;
    }
    style_value(r, node, key, after);
    if (!strcmp(before, after)) {
      break;
    }
    ZxValue pair[] = {zx_void(), zx_void(), zx_utf8(r, key)};
    ZxRoots keep = {r->roots, pair, 3};
    r->roots = &keep;
    ZxValue property = pair[2];
    wa_css_remove(r, node, WA_TRANSITION, property);
    pair[0] = own_fields(r);
    pair[1] = own_fields(r);
    char member[64];
    member_of(key, member);
    put(r, pair[0], member, zx_utf8(r, before));
    put(r, pair[1], member, zx_utf8(r, after));
    wa_css_play(r, node, WA_TRANSITION, property, zx_array(r, pair, 2), i - 1);
    r->roots = keep.parent;
    break;
  }
  page_close();
}

static ZxValue wa_css_name(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)fn;
  (void)n;
  ZxValue *s = wa_data(r, args[1].heap->items[0], WA_ANIMATION);
  if (s[WA_KIND].number != args[0].number) {
    wa_error(r);
  }
  return s[WA_CSS_NAME];
}

static ZxValue wa_element(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  Node *target = zx_userdata_data(a[0], &node_class);
  if (!target ||
      (target->html.type != HTML_ELEMENT && target->html.type != HTML_DOCUMENT &&
       target->shadow_host.type != ZX_USERDATA)) {
    wa_error(r);
  }
  Node *doc = unwrap(tree_document(target));
  if (zx_truth(args[0])) {
    if (!n || target->html.type != HTML_ELEMENT) {
      wa_error(r);
    }
    ZxValue options = n >= 2 ? a[2] : zx_void();
    ZxValue effect = wa_effect(r, doc, a[0], a[1], options);
    ZxRoots roots = {r->roots, &effect, 1};
    r->roots = &roots;
    ZxValue id = wa_get(r, options, "id"), timeline = wa_get(r, options, "timeline"),
            self = wa_new(r, doc, effect, timeline, WA_ANIMATION);
    ZxValue *s = wa_data(r, self, WA_ANIMATION);
    s[WA_RANGE_START] = wa_range(r, wa_get(r, options, "rangeStart"), 0);
    s[WA_RANGE_END] = wa_range(r, wa_get(r, options, "rangeEnd"), 1);
    if (id.type != ZX_VOID) {
      s[WA_ID] = zx_text(r, id);
    }
    wa_play(r, self, s, 0);
    r->roots = roots.parent;
    return self;
  }
  int subtree =
      target->html.type != HTML_ELEMENT || (n && zx_truth(wa_get(r, a[1], "subtree")));
  page_open();
  wa_css_update(r, target);
  if (subtree) {
    for (Node *p = first(target); p; p = following(target, p)) {
      wa_css_update(r, p);
    }
  }
  page_close();
  ZxValue list = doc->animations, out = zx_array(r, NULL, 0);
  if (list.type == ZX_ARRAY) {
    for (size_t i = 0; i < list.heap->length; i++) {
      ZxValue self = list.heap->items[i], *s = wa_data(r, self, WA_ANIMATION);
      if (s[WA_EFFECT_SLOT].type == ZX_NULL) {
        continue;
      }
      ZxValue *e = wa_data(r, s[WA_EFFECT_SLOT], WA_KEYFRAMES);
      Node *node = zx_userdata_data(e[WE_TARGET], &node_class);
      if (!node) {
        continue;
      }
      if (subtree) {
        while (node && node != target) {
          node = parent(node);
        }
      }
      if (node == target &&
          (s[WA_STATE].number == WA_RUNNING || zx_truth(s[WA_PENDING]) ||
           wa_sample_time(r, s, e, 0).type == ZX_NUMBER)) {
        push(r, out, self);
      }
    }
  }
  return out;
}

static ZxValue animation_ctor(ZxRuntime *r, ZxValue fn, const ZxValue *a, size_t n) {
  (void)fn;
  (void)a;
  (void)n;
  wa_error(r);
}

static ZxValue construct_animation(ZxRuntime *r, ZxValue ctor, ZxValue args) {
  int kind = (int)ctor.heap->items[0].number;
  Node *doc = unwrap(ctor.heap->items[1]);
  size_t n = args.heap->length;
  ZxValue *a = args.heap->items;
  if (kind == WA_SCROLL || kind == WA_VIEW) {
    return wa_scroll_timeline(r, doc, kind, n ? a[0] : zx_void());
  }
  if (kind == WA_DOCUMENT) {
    ZxValue origin = n ? wa_get(r, a[0], "originTime") : zx_void();
    return wa_timeline(r, doc, origin.type == ZX_VOID ? 0 : wa_number(r, origin));
  }
  if (kind == WA_ANIMATION) {
    return wa_new(r, doc, n ? a[0] : zx_null(), n > 1 ? a[1] : zx_void(), WA_ANIMATION);
  }
  if (kind == WA_KEYFRAMES) {
    if (n == 1) {
      ZxValue *e = wa_data(r, a[0], WA_KEYFRAMES);
      ZxValue obj = wa_effect(r, doc, e[WE_TARGET], zx_null(), e[WE_TIMING]);
      ZxValue *copy = wa_data(r, obj, WA_KEYFRAMES);
      copy[WE_FRAMES] = clone_value(r, e[WE_FRAMES]);
      copy[WE_COMPOSITE] = e[WE_COMPOSITE];
      copy[WE_PSEUDO] = e[WE_PSEUDO];
      return obj;
    }
    if (n >= 2) {
      return wa_effect(r, doc, a[0], a[1], n > 2 ? a[2] : zx_void());
    }
  }
  wa_error(r);
}

/* The update callback always gets its turn, even after an early skip. The
 * ready promise describes the visual phase, finished also waits for update. */
enum {
  VT_DOCUMENT,
  VT_CALLBACK,
  VT_TYPES,
  VT_READY,
  VT_UPDATED,
  VT_FINISHED,
  VT_PHASE,
  VT_COUNT
};

enum { VT_WAITING, VT_SKIPPED, VT_SHOWING, VT_DONE };

/* A deletion before the cursor shifts its index back. A clear retains the
 * current index, so a new list resumes at the same position. */
enum {
  ORDERED_SET,
  ORDERED_POSITION,
  ORDERED_LAST,
  ORDERED_GENERATION,
  ORDERED_PAIRS,
  ORDERED_VALUES,
  ORDERED_CURSOR_SIZE
};

static ZxValue ordered_advance(ZxRuntime *r, ZxValue *cursor) {
  if (cursor[ORDERED_SET].type == ZX_VOID) {
    return zx_void();
  }
  ZxValue *data = cursor[ORDERED_SET].heap->items, order = data[1];
  size_t at = (size_t)cursor[ORDERED_POSITION].number;
  if (cursor[ORDERED_GENERATION].number == data[3].number) {
    while (at && (at > order.heap->length ||
                  order.heap->items[at - 1].number > cursor[ORDERED_LAST].number)) {
      at--;
    }
  }
  if (at >= order.heap->length) {
    cursor[ORDERED_SET] = zx_void();
    return zx_void();
  }
  cursor[ORDERED_POSITION] = zx_number((double)at + 1);
  cursor[ORDERED_LAST] = order.heap->items[at];
  cursor[ORDERED_GENERATION] = data[3];
  ZxValue item = data[0].heap->items[at];
  if (zx_truth(cursor[ORDERED_PAIRS])) {
    ZxValue values = cursor[ORDERED_VALUES];
    ZxValue pair[] = {item, values.type == ZX_ARRAY ? values.heap->items[at] : item};
    return zx_array(r, pair, 2);
  }
  ZxValue values = cursor[ORDERED_VALUES];
  return values.type == ZX_ARRAY ? values.heap->items[at] : item;
}

static ZxValue ordered_next(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)args;
  (void)count;
  ZxValue item = ordered_advance(r, fn.heap->items);
  ZxRoots keep = {r->roots, &item, 1};
  r->roots = &keep;
  ZxValue result = zx_object(r, NULL, NULL, 0);
  put(r, result, "value", item);
  put(r, result, "done", zx_boolean(item.type == ZX_VOID));
  r->roots = keep.parent;
  return result;
}

static ZxValue ordered_iter_self(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)r;
  (void)args;
  (void)count;
  return fn.heap->items[0];
}

/* Set iterators use their keys as values. A map keeps a parallel value list,
 * so replacing a value does not invalidate a live iterator or reorder keys. */
static ZxValue ordered_iteration(ZxRuntime *r, const ZxValue *args, ZxValue set,
                                 ZxValue values) {
  ZxValue *a = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  char op[64];
  member_name(args[0], op);
  if (!strcmp(op, "size")) {
    return zx_number((double)set.heap->items[0].heap->length);
  }
  ZxValue cursor[ORDERED_CURSOR_SIZE] = {
      set,
      zx_number(0),
      zx_number(0),
      set.heap->items[3],
      zx_boolean(!strcmp(op, "entries")),
      !strcmp(op, "keys") || !strcmp(op, "forEach") ? zx_void() : values};
  if (!strcmp(op, "forEach")) {
    if (!n || a[1].type != ZX_FUNCTION) {
      dom_exception(r, "TypeError", "Expected a callback");
    }
    for (;;) {
      ZxValue item = ordered_advance(r, cursor);
      if (item.type == ZX_VOID) {
        return zx_void();
      }
      size_t at = (size_t)cursor[ORDERED_POSITION].number - 1;
      ZxValue value = values.type == ZX_ARRAY ? values.heap->items[at] : item;
      ZxValue call[] = {value, item, a[0]};
      zx_call_this(r, a[1], n > 1 ? a[2] : zx_void(), call, 3);
    }
  }
  ZxValue iterator = zx_object(r, NULL, NULL, 0);
  put(r, iterator, "next",
      zx_native_closure(r, ordered_next, cursor, ORDERED_CURSOR_SIZE));
  zx_set(r, iterator, well_known(r, "iterator"),
         zx_native_closure(r, ordered_iter_self, &iterator, 1));
  return iterator;
}

static ZxValue ordered_set_member(ZxRuntime *r, const ZxValue *args, ZxValue set,
                                  int key) {
  ZxValue *a = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  char op[64];
  member_name(args[0], op);
  if (token_in("size keys values entries forEach", op)) {
    return ordered_iteration(r, args, set, zx_void());
  }
  if (!strcmp(op, "clear")) {
    set.heap->items[3].number++;
  }
  if (key == HOST_FONT_SET_KEY && n && token_in("add delete has", op)) {
    webidl_state(r, a[1], HOST_FONT_FACE_KEY);
  } else if (key == HOST_HIGHLIGHT_KEY && n && strcmp(op, "clear")) {
    if (list_class(a[1]) != DOM_RANGE && list_class(a[1]) != STATIC_RANGE) {
      dom_exception(r, "TypeError", "Expected an AbstractRange");
    }
  } else if (n && zx_is_symbol(a[1]) && token_in("add delete has", op)) {
    dom_exception(r, "TypeError", "Expected a transition type");
  }
  return ordered_set_method(r, set.heap->items, a[0], op, a + 1, n,
                            key != HOST_TRANSITION_TYPES_KEY);
}

static ZxValue vt_set_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  return ordered_set_member(
      r, args, webidl_state(r, args[1].heap->items[0], HOST_TRANSITION_TYPES_KEY),
      HOST_TRANSITION_TYPES_KEY);
}

static ZxValue *vt_state(ZxRuntime *r, ZxValue self) {
  return webidl_state(r, self, HOST_TRANSITION_KEY).heap->items;
}

static void vt_clear(ZxValue self, ZxValue *s) {
  Node *doc = unwrap(s[VT_DOCUMENT]);
  if (zx_same_value(doc->view_transition, self)) {
    doc->view_transition = zx_null();
  }
}

static void vt_skip(ZxRuntime *r, ZxValue self) {
  ZxValue *s = vt_state(r, self);
  if (s[VT_PHASE].number == VT_WAITING) {
    s[VT_PHASE] = zx_number(VT_SKIPPED);
    zx_promise_reject(r, s[VT_READY],
                      dom_error(r, "AbortError", "View transition skipped"));
  } else if (s[VT_PHASE].number == VT_SHOWING) {
    s[VT_PHASE] = zx_number(VT_DONE);
    zx_promise_resolve(r, s[VT_FINISHED], zx_void());
  }
  vt_clear(self, s);
}

static ZxValue vt_finish(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  ZxValue self = fn.heap->items[0], *s = vt_state(r, self);
  if (s[VT_PHASE].number == VT_SHOWING) {
    s[VT_PHASE] = zx_number(VT_DONE);
    vt_clear(self, s);
    zx_promise_resolve(r, s[VT_FINISHED], zx_void());
  }
  return zx_void();
}

static ZxValue vt_updated(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue self = args[0], *s = vt_state(r, self);
  zx_promise_resolve(r, s[VT_UPDATED], zx_void());
  if (s[VT_PHASE].number == VT_SKIPPED) {
    s[VT_PHASE] = zx_number(VT_DONE);
    zx_promise_resolve(r, s[VT_FINISHED], zx_void());
  } else {
    s[VT_PHASE] = zx_number(VT_SHOWING);
    zx_promise_resolve(r, s[VT_READY], zx_void());
    document_task(r, s[VT_DOCUMENT], zx_native_closure(r, vt_finish, &self, 1),
                  zx_array(r, NULL, 0), 1000. / 60, 0, 1);
  }
  return zx_void();
}

static ZxValue vt_failed(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue *s = vt_state(r, args[0]);
  if (s[VT_PHASE].number != VT_SKIPPED) {
    zx_promise_reject(r, s[VT_READY], args[1]);
  }
  s[VT_PHASE] = zx_number(VT_DONE);
  vt_clear(args[0], s);
  zx_promise_reject(r, s[VT_UPDATED], args[1]);
  zx_promise_reject(r, s[VT_FINISHED], args[1]);
  return zx_void();
}

static ZxValue vt_update(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  ZxValue live[] = {fn.heap->items[0], zx_void(), zx_void(), zx_void()};
  ZxRoots keep = {r->roots, live, 4};
  r->roots = &keep;
  ZxValue *s = vt_state(r, live[0]);
  int ok = s[VT_CALLBACK].type != ZX_FUNCTION ||
           zx_protected_call(r, s[VT_CALLBACK], NULL, 0, &live[1]);
  s[VT_CALLBACK] = zx_void();
  if (!ok) {
    vt_failed(r, zx_void(), live, 2);
  } else if (zx_is_promise(live[1])) {
    live[2] = zx_native_closure(r, vt_updated, NULL, 0);
    live[3] = zx_native_closure(r, vt_failed, NULL, 0);
    zx_awaitable_react(r, live[1], live[2], live[3], live[0]);
  } else {
    vt_updated(r, zx_void(), live, 2);
  }
  r->roots = keep.parent;
  return zx_void();
}

static ZxValue vt_member(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue self = args[1].heap->items[0];
  if (args[0].type == ZX_VOID) {
    vt_skip(r, self);
    return zx_void();
  }
  return vt_state(r, self)[(int)args[0].number];
}

static ZxValue vt_document(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items;
  Node *doc = zx_userdata_data(a[0], &node_class);
  if (!doc || doc->html.type != HTML_DOCUMENT) {
    dom_exception(r, "TypeError", "Expected a Document");
  }
  if (!zx_truth(args[0])) {
    return doc->view_transition.type == ZX_VOID ? zx_null() : doc->view_transition;
  }
  ZxValue options = args[1].heap->length > 1 ? a[1] : zx_void();
  if (options.type != ZX_NULL && options.type != ZX_VOID && !webidl_object(options)) {
    dom_exception(r, "TypeError", "Invalid view transition options");
  }
  ZxValue live[] = {zx_array(r, NULL, VT_COUNT), zx_void(), zx_void(), zx_void()};
  ZxRoots keep = {r->roots, live, 4};
  r->roots = &keep;
  ZxValue *s = live[0].heap->items;
  s[VT_DOCUMENT] = doc->self;
  s[VT_PHASE] = zx_number(VT_WAITING);
  live[1] = zx_array(r, NULL, 4);
  live[1].heap->items[3] = zx_number(0);
  live[1].heap->items[0] = zx_array(r, NULL, 0);
  live[1].heap->items[1] = zx_array(r, NULL, 0);
  live[1].heap->items[2] = zx_number(0);
  if (options.type == ZX_FUNCTION) {
    s[VT_CALLBACK] = options;
  } else {
    live[2] = wa_get(r, options, "types");
    if (live[2].type != ZX_VOID && live[2].type != ZX_NULL) {
      if (!webidl_object(live[2]) ||
          (live[2].type != ZX_ARRAY &&
           zx_get(r, live[2], well_known(r, "iterator")).type != ZX_FUNCTION)) {
        dom_exception(r, "TypeError", "Expected a sequence of transition types");
      }
      live[2] = zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), &live[2], 1);
      for (size_t i = 0; i < live[2].heap->length; i++) {
        ZxValue value = live[2].heap->items[i];
        if (zx_is_symbol(value)) {
          dom_exception(r, "TypeError", "Expected a transition type");
        }
        string_set_method(r, live[1].heap->items, zx_void(), "add", &value, 1);
      }
    }
    s[VT_CALLBACK] = wa_get(r, options, "update");
    if (s[VT_CALLBACK].type != ZX_VOID && s[VT_CALLBACK].type != ZX_NULL &&
        s[VT_CALLBACK].type != ZX_FUNCTION) {
      dom_exception(r, "TypeError", "Expected a transition update callback");
    }
  }
  ZxValue fields = doc->window.heap->items[0].heap->items[1];
  s[VT_TYPES] =
      webidl_instance(r, HOST_TRANSITION_TYPES_KEY, "ViewTransitionTypeSet", live[1],
                      class_prototype(r, fields, "ViewTransitionTypeSet"));
  for (int i = VT_READY; i <= VT_FINISHED; i++) {
    s[i] = navigation_promise(r);
  }
  live[3] = webidl_instance(r, HOST_TRANSITION_KEY, "ViewTransition", live[0],
                            class_prototype(r, fields, "ViewTransition"));
  if (doc->view_transition.type == ZX_OBJECT) {
    vt_skip(r, doc->view_transition);
  }
  doc->view_transition = live[3];
  document_task(r, doc->self, zx_native_closure(r, vt_update, &live[3], 1),
                zx_array(r, NULL, 0), 0, 0, 0);
  r->roots = keep.parent;
  return live[3];
}

static void ordered_set_prototype(ZxRuntime *r, ZxValue set, ZxNative entry) {
  webidl_accessor(r, set, "size", entry, zx_utf8(r, "size"));
  const char *methods[] = {"add", "delete", "has", "clear"};
  for (int i = 0; i < 4; i++) {
    om_method(r, set, methods[i], entry, zx_utf8(r, methods[i]), i != 3);
  }
  om_iterable(r, set, entry, 0);
}

static void vt_globals(ZxRuntime *r, ZxValue fields, ZxValue document) {
  ZxValue proto = webidl_interface(r, fields, "ViewTransition"),
          set = webidl_interface(r, fields, "ViewTransitionTypeSet");
  const char *props[] = {"types", "ready", "updateCallbackDone", "finished"};
  for (int i = VT_TYPES; i <= VT_FINISHED; i++) {
    webidl_getter(r, proto, props[i - VT_TYPES], vt_member, i);
  }
  om_method(r, proto, "skipTransition", vt_member, zx_void(), 0);
  ordered_set_prototype(r, set, vt_set_member);
  webidl_getter(r, document, "activeViewTransition", vt_document, 0);
  om_method(r, document, "startViewTransition", vt_document, zx_boolean(1), 0);
}

/* The CSS Font Loading interfaces share the descriptor grammar used by
 * @font-face. Only a decoded face can be selected by the text shaper. */
enum {
  FF_FAMILY,
  FF_STYLE,
  FF_WEIGHT,
  FF_STRETCH,
  FF_UNICODE,
  FF_FEATURE,
  FF_VARIATION,
  FF_DISPLAY,
  FF_ASCENT,
  FF_DESCENT,
  FF_GAP,
  FF_STATUS,
  FF_LOADED,
  FF_DOCUMENT,
  FF_SOURCE,
  FF_DATA,
  FF_COUNT
};

static const char *const font_properties[] = {"family",
                                              "style",
                                              "weight",
                                              "stretch",
                                              "unicodeRange",
                                              "featureSettings",
                                              "variationSettings",
                                              "display",
                                              "ascentOverride",
                                              "descentOverride",
                                              "lineGapOverride",
                                              "status",
                                              "loaded"};
static const char *const font_descriptors[] = {"font-family",
                                               "font-style",
                                               "font-weight",
                                               "font-width",
                                               "unicode-range",
                                               "font-feature-settings",
                                               "font-variation-settings",
                                               "font-display",
                                               "ascent-override",
                                               "descent-override",
                                               "line-gap-override"};
static const char *const font_handlers[] = {"onloading", "onloadingdone",
                                            "onloadingerror"};

/* The first four slots are the ordered set's values, insertion numbers,
 * serial and generation. Each loading cycle owns its own ready promise. */
enum {
  FS_READY = 4,
  FS_PENDING,
  FS_SUCCESS,
  FS_FAILED,
  FS_HANDLERS,
  FS_COUNT = FS_HANDLERS + 3
};

static ZxValue font_set_data(ZxRuntime *r, ZxValue self) {
  return webidl_state(r, hidden_state(r, self), HOST_FONT_SET_KEY);
}

static ZxValue *face_data(ZxRuntime *r, ZxValue self) {
  return webidl_state(r, self, HOST_FONT_FACE_KEY).heap->items;
}

static int face_named(ZxRuntime *r, ZxValue *face, const char *family) {
  char names[BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME];
  char *name = zx_to_utf8(r, face[FF_FAMILY]);
  int match = css_font_families(name, names) == 1 && !strcasecmp(names[0], family);
  free(name);
  return match;
}

static ZxValue font_load(ZxRuntime *, ZxValue, ZxValue *);

static cairo_font_face_t *document_font(ZxRuntime *r, Node *node, const char *family) {
  ZxValue set = tree_root(node)->fonts;
  if (set.type == ZX_VOID) {
    return NULL;
  }
  ZxValue faces = font_set_data(r, set).heap->items[0];
  for (size_t i = faces.heap->length; i; i--) {
    ZxValue *face = face_data(r, faces.heap->items[i - 1]);
    if (!face_named(r, face, family)) {
      continue;
    }
    if (face[FF_DATA].type != ZX_USERDATA) {
      font_load(r, faces.heap->items[i - 1], face);
    }
    if (face[FF_DATA].type == ZX_USERDATA) {
      return zx_userdata_data(face[FF_DATA], &loaded_face_class);
    }
  }
  return NULL;
}

/* Read one validated unicode-range, expanding wildcards for both
 * serialization and character matching. */
static const char *font_range(const char *text, unsigned *first, unsigned *last) {
  const char *space = " \n\t\r\f";
  text += strspn(text, space);
  if (strncasecmp(text, "U+", 2)) {
    return NULL;
  }
  char *end;
  *first = *last = (unsigned)strtoul(text + 2, &end, 16);
  if (*end == '-') {
    *last = (unsigned)strtoul(end + 1, &end, 16);
  } else {
    while (*end == '?') {
      *first <<= 4;
      *last = (*last << 4) | 15;
      end++;
    }
  }
  end += strspn(end, space);
  return *end == ',' ? end + 1 : end;
}

static int font_includes(ZxRuntime *r, ZxValue ranges, ZxValue text) {
  char *raw = zx_to_utf8(r, ranges);
  const char *p = raw;
  int match = 0;
  while (p && *p && !match) {
    unsigned start, end;
    p = font_range(p, &start, &end);
    if (!p) {
      break;
    }
    for (size_t i = 0; i < text.heap->length;) {
      unsigned c = text_scalar(text.heap->text, text.heap->length, &i);
      if (c >= start && c <= end) {
        match = 1;
        break;
      }
    }
  }
  free(raw);
  return match;
}

static ZxValue font_descriptor(ZxRuntime *r, int slot, ZxValue value) {
  value = zx_text(r, value);
  char *raw = zx_to_utf8(r, value);
  if (!css_descriptor_matches("font-face", font_descriptors[slot], raw)) {
    value = zx_void();
  } else if (slot == FF_UNICODE) {
    RenderedText output = {0};
    const char *p = raw;
    while (p && *p) {
      unsigned start, end;
      p = font_range(p, &start, &end);
      if (!p) {
        break;
      }
      char range[32];
      if (start == end) {
        snprintf(range, sizeof range, "U+%X", start);
      } else {
        snprintf(range, sizeof range, "U+%X-%X", start, end);
      }
      if (output.length) {
        text_put(&output, ", ");
      }
      text_put(&output, range);
    }
    value = text_done(r, &output);
    if (!p) {
      value = zx_void();
    }
  }
  free(raw);
  return value;
}

static ZxValue font_url(ZxRuntime *r, const char *url) {
  if (!strncasecmp(url, "blob:", 5)) {
    BlobData *blob = zx_userdata_data(lookup_blob(r, url), &blob_class);
    return blob ? font_memory(r, blob->bytes, blob->size) : zx_void();
  }
  const char *comma = strchr(url, ',');
  if (strncasecmp(url, "data:", 5) || !comma) {
    return zx_void();
  }
  char *bytes = strndup(comma + 1, strcspn(comma + 1, "#"));
  if (!bytes) {
    zx_error("out of memory");
  }
  size_t length = decode_percent(bytes);
  ZxValue face;
  if (comma - url >= 7 && !strncasecmp(comma - 7, ";base64", 7)) {
    image_backend();
    unsigned char *decoded = decoder.base64(bytes, &length);
    face = font_memory(r, decoded, length);
    if (decoded) {
      decoder.release(decoded);
    }
  } else {
    face = font_memory(r, bytes, length);
  }
  free(bytes);
  return face;
}

/* A CSS token keeps a short decoded name. Validate long resources using their
 * token kind, and retain the complete original URL for the font decoder. */
static int valid_font_source(const char *source) {
  RenderedText syntax = {0};
  const char *at = source;
  for (;;) {
    CssLexeme token;
    css_token_next(&at, &token);
    if (!token.kind) {
      break;
    }
    if (token.truncated && token.kind == CSS_TOKEN_URL) {
      text_put(&syntax, "url(x)");
    } else if (token.truncated && token.kind == CSS_TOKEN_STRING) {
      text_put(&syntax, "\"x\"");
    } else {
      text_token(&syntax, &token);
    }
  }
  rendered_byte(&syntax, 0);
  int valid = css_descriptor_matches("font-face", "src", syntax.bytes);
  free(syntax.bytes);
  return valid;
}

static ZxValue load_font_source(ZxRuntime *r, ZxValue source, int local_only) {
  char *raw = zx_to_utf8(r, source);
  const char *p = raw;
  ZxValue face = zx_void();
  while (*p && face.type == ZX_VOID) {
    CssLexeme token;
    next_word(&p, &token);
    int local = token.kind == CSS_TOKEN_FUNCTION && !strcasecmp(token.text, "local");
    if (!local && local_only) {
      break;
    }
    if (token.kind == CSS_TOKEN_URL && !token.truncated) {
      face = font_url(r, token.text);
    } else {
      const char *begin = p, *end;
      if (token.kind == CSS_TOKEN_URL) {
        begin = memchr(token.start, '(', token.length);
        if (!begin) {
          break;
        }
        begin++;
        end = p - (p[-1] == ')');
      } else {
        do {
          css_token_next(&p, &token);
        } while (token.kind && token.kind != ')');
        end = token.start;
      }
      while (begin < end && isspace((unsigned char)*begin)) {
        begin++;
      }
      while (end > begin && isspace((unsigned char)end[-1])) {
        end--;
      }
      if (end - begin >= 2 && (*begin == '"' || *begin == '\'') && end[-1] == *begin) {
        begin++;
        end--;
      }
      char *name = strndup(begin, (size_t)(end - begin));
      if (!name) {
        zx_error("out of memory");
      }
      face = local ? font_local(r, name) : font_url(r, name);
      free(name);
    }
    do {
      css_token_next(&p, &token);
    } while (token.kind && token.kind != ',');
  }
  free(raw);
  return face;
}

static void font_event(ZxRuntime *r, ZxValue set, const char *type, ZxValue faces) {
  ZxValue init = own_fields(r);
  if (faces.type == ZX_ARRAY) {
    put(r, init, "fontfaces", faces);
  }
  dispatch_event(r, set,
                 make_event(r, event_class_named("FontFaceSetLoadEvent"),
                            zx_utf8(r, type), init, 1));
}

static ZxValue font_loading(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)args;
  (void)count;
  font_event(r, fn.heap->items[0], "loading", zx_void());
  return zx_void();
}

static ZxValue font_completion(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)args;
  (void)count;
  ZxValue set = fn.heap->items[0], *s = font_set_data(r, set).heap->items;
  if (s[FS_PENDING].number || s[FS_SUCCESS].type != ZX_ARRAY) {
    return zx_void();
  }
  ZxValue live[] = {s[FS_SUCCESS], s[FS_FAILED]};
  ZxRoots keep = {r->roots, live, 2};
  r->roots = &keep;
  s[FS_SUCCESS] = s[FS_FAILED] = zx_void();
  zx_promise_resolve(r, s[FS_READY], set);
  font_event(r, set, "loadingdone", live[0]);
  if (live[1].heap->length) {
    font_event(r, set, "loadingerror", live[1]);
  }
  r->roots = keep.parent;
  return zx_void();
}

static void font_settle(ZxRuntime *r, ZxValue self, ZxValue *f, const char *error) {
  if (error) {
    f[FF_STATUS] = zx_utf8(r, "error");
    zx_promise_reject(r, f[FF_LOADED], dom_error(r, error, "Could not load the font"));
  } else {
    f[FF_STATUS] = zx_utf8(r, "loaded");
    zx_promise_resolve(r, f[FF_LOADED], self);
  }
}

static ZxValue font_finish(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)args;
  (void)count;
  ZxValue self = fn.heap->items[0], set = fn.heap->items[1], *f = face_data(r, self);
  if (f[FF_DATA].type != ZX_USERDATA) {
    f[FF_DATA] = load_font_source(r, f[FF_SOURCE], 0);
  }
  int ok = f[FF_DATA].type == ZX_USERDATA;
  font_settle(r, self, f, ok ? NULL : "NetworkError");
  if (set.type != ZX_VOID) {
    ZxValue *s = font_set_data(r, set).heap->items;
    push(r, s[ok ? FS_SUCCESS : FS_FAILED], self);
    if (!--s[FS_PENDING].number) {
      document_task(r, f[FF_DOCUMENT], zx_native_closure(r, font_completion, &set, 1),
                    zx_array(r, NULL, 0), 0, 0, 0);
    }
  }
  return zx_void();
}

static ZxValue font_load(ZxRuntime *r, ZxValue self, ZxValue *f) {
  if (zx_same_value(f[FF_STATUS], zx_utf8(r, "unloaded"))) {
    f[FF_STATUS] = zx_utf8(r, "loading");
    ZxValue set = unwrap(f[FF_DOCUMENT])->fonts, *s = font_set_data(r, set).heap->items,
            faces = s[0];
    ZxValue captures[] = {self, zx_void()};
    for (size_t i = 0; i < faces.heap->length; i++) {
      if (!zx_same_value(faces.heap->items[i], self)) {
        continue;
      }
      captures[1] = set;
      s[FS_PENDING].number++;
      if (s[FS_SUCCESS].type != ZX_ARRAY) {
        s[FS_READY] = zx_promise_new(r);
        s[FS_SUCCESS] = zx_array(r, NULL, 0);
        s[FS_FAILED] = zx_array(r, NULL, 0);
        document_task(r, f[FF_DOCUMENT], zx_native_closure(r, font_loading, &set, 1),
                      zx_array(r, NULL, 0), 0, 0, 0);
      }
      break;
    }
    ZxValue finish = zx_native_closure(r, font_finish, captures, 2);
    ZxRoots keep = {r->roots, &finish, 1};
    r->roots = &keep;
    f[FF_DATA] = load_font_source(r, f[FF_SOURCE], 1);
    if (f[FF_DATA].type == ZX_USERDATA) {
      zx_call(r, finish, NULL, 0);
    } else {
      document_task(r, f[FF_DOCUMENT], finish, zx_array(r, NULL, 0), 0, 0, 0);
    }
    r->roots = keep.parent;
  }
  return f[FF_LOADED];
}

static ZxValue font_ctor(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "FontFace requires new");
}

static ZxValue construct_font(ZxRuntime *r, ZxValue ctor, ZxValue args) {
  size_t n = args.heap->length;
  ZxValue *a = args.heap->items;
  if (n < 2 ||
      (n > 2 && a[2].type != ZX_VOID && a[2].type != ZX_NULL && !webidl_object(a[2]))) {
    dom_exception(r, "TypeError", "Invalid FontFace arguments");
  }
  ZxValue live[] = {zx_array(r, NULL, FF_COUNT), zx_void()};
  ZxRoots keep = {r->roots, live, 2};
  r->roots = &keep;
  ZxValue *f = live[0].heap->items;
  f[FF_DOCUMENT] = ctor.heap->items[0];
  f[FF_LOADED] = navigation_promise(r);
  f[FF_STATUS] = zx_utf8(r, "unloaded");
  int valid = 1;
  for (int i = FF_FAMILY; i < FF_STATUS; i++) {
    ZxValue val = i == FF_FAMILY                 ? a[0]
                  : n > 2 && webidl_object(a[2]) ? field(r, a[2], font_properties[i])
                                                 : zx_void();
    if (val.type != ZX_VOID || i == FF_FAMILY) {
      f[i] = font_descriptor(r, i, val);
      if (f[i].type != ZX_VOID) {
        continue;
      }
      valid = 0;
    }
    f[i] = zx_utf8(r, i == FF_FAMILY    ? ""
                      : i == FF_DISPLAY ? "auto"
                      : i == FF_UNICODE ? "U+0-10FFFF"
                                        : "normal");
  }
  live[1] = webidl_instance(r, HOST_FONT_FACE_KEY, "FontFace", live[0],
                            field(r, ctor, "prototype"));
  if (valid && a[1].type == ZX_USERDATA &&
      token_in("ArrayBuffer TypedArray DataView", a[1].heap->userdata_class->name)) {
    BlobData data = {0};
    blob_part(r, &data, a[1], 0);
    f[FF_DATA] = font_memory(r, data.bytes, data.size);
    free(data.bytes);
    valid = f[FF_DATA].type == ZX_USERDATA;
    if (valid) {
      font_settle(r, live[1], f, NULL);
    }
  } else if (valid) {
    f[FF_SOURCE] = zx_text(r, a[1]);
    char *raw = zx_to_utf8(r, f[FF_SOURCE]);
    valid = valid_font_source(raw);
    free(raw);
  }
  if (!valid) {
    font_settle(r, live[1], f, "SyntaxError");
  }
  r->roots = keep.parent;
  return live[1];
}

static ZxValue font_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items, *f = face_data(r, a[0]);
  if (args[0].type == ZX_VOID) {
    return font_load(r, a[0], f);
  }
  int slot = (int)args[0].number;
  if (slot < FF_STATUS && args[1].heap->length > 1) {
    ZxValue next = font_descriptor(r, slot, a[1]);
    if (next.type == ZX_VOID) {
      throw_dom_exception(r, "SyntaxError", "Invalid font descriptor");
    }
    f[slot] = next;
    return zx_void();
  }
  return f[slot];
}

/* A load request retains its own ordered match list even if the set changes
 * while a source is being decoded. */
static ZxValue font_request_update(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t count) {
  (void)count;
  ZxValue *request = args[0].heap->items;
  if (zx_truth(fn.heap->items[0])) {
    zx_promise_reject(r, request[0], args[1]);
  } else if (!--request[2].number) {
    zx_promise_resolve(r, request[0], request[1]);
  }
  return zx_void();
}

static ZxValue font_request(ZxRuntime *r, ZxValue faces, const ZxValue *a, size_t n,
                            int load) {
  if (!n) {
    dom_exception(r, "TypeError", "Expected a font shorthand");
  }
  ZxValue live[] = {zx_text(r, a[0]), zx_void(), zx_void(),
                    zx_void(),        zx_void(), zx_void()};
  ZxRoots keep = {r->roots, live, 6};
  r->roots = &keep;
  live[1] = n > 1 && a[1].type != ZX_VOID ? zx_text(r, a[1]) : zx_utf8(r, " ");
  char *raw = zx_to_utf8(r, live[0]), names[BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME];
  Declarations list = {0};
  declare(&list, "font", raw, 0);
  free(raw);
  Declaration *families = declaration_named(&list, "font-family");
  int total = families ? css_font_families(families->value, names) : 0;
  declarations_free(&list);
  live[2] = load ? zx_promise_new(r) : zx_boolean(1);
  if (!total) {
    if (!load) {
      throw_dom_exception(r, "SyntaxError", "Invalid font shorthand");
    }
    zx_promise_reject(r, live[2],
                      dom_error(r, "SyntaxError", "Invalid font shorthand"));
  } else {
    live[3] = zx_array(r, NULL, 0);
    for (int j = 0; j < total; j++) {
      for (size_t i = 0; i < faces.heap->length; i++) {
        ZxValue face = faces.heap->items[i], *f = face_data(r, face);
        if (!face_named(r, f, names[j]) || !font_includes(r, f[FF_UNICODE], live[1])) {
          continue;
        }
        if (load) {
          push(r, live[3], face);
        } else if (f[FF_DATA].type != ZX_USERDATA) {
          live[2] = zx_boolean(0);
        }
      }
    }
    if (load) {
      size_t length = live[3].heap->length;
      if (!length) {
        zx_promise_resolve(r, live[2], live[3]);
      } else {
        ZxValue request[] = {live[2], live[3], zx_number((double)length)};
        live[4] = zx_array(r, request, 3);
        ZxValue ok = zx_boolean(0), fail = zx_boolean(1);
        live[5] = zx_native_closure(r, font_request_update, &ok, 1);
        live[0] = zx_native_closure(r, font_request_update, &fail, 1);
        for (size_t i = 0; i < length; i++) {
          ZxValue face = live[3].heap->items[i];
          zx_awaitable_react(r, font_load(r, face, face_data(r, face)), live[5],
                             live[0], live[4]);
        }
      }
    }
  }
  r->roots = keep.parent;
  return live[2];
}

static ZxValue font_set_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  if (args[0].type == ZX_VOID) {
    Node *doc = zx_userdata_data(a[0], &node_class);
    if (!doc || doc->html.type != HTML_DOCUMENT) {
      dom_exception(r, "TypeError", "Expected a Document");
    }
    return doc->fonts;
  }
  ZxValue data = font_set_data(r, a[0]), *s = data.heap->items;
  if (args[0].type == ZX_NUMBER) {
    int slot = (int)args[0].number;
    if (slot == FS_PENDING) {
      return zx_utf8(r, s[FS_SUCCESS].type == ZX_ARRAY ? "loading" : "loaded");
    }
    if (slot >= FS_HANDLERS && n) {
      s[slot] = handler_value(a[1]);
      place_handler(r, hidden_state(r, a[0]),
                    zx_utf8(r, font_handlers[slot - FS_HANDLERS] + 2),
                    s[slot].type != ZX_NULL, 0);
      return zx_void();
    }
    return s[slot];
  }
  char op[64];
  member_name(args[0], op);
  if (token_in("check load", op)) {
    return font_request(r, s[0], a + 1, n, !strcmp(op, "load"));
  }
  return ordered_set_member(r, args, data, HOST_FONT_SET_KEY);
}

static void font_globals(ZxRuntime *r, Node *doc, ZxValue fields, ZxValue document) {
  ZxValue ctor = zx_native_closure(r, font_ctor, &doc->self, 1);
  put(r, fields, "FontFace", ctor);
  give_prototype(r, ctor, zx_utf8(r, "FontFace"));
  ZxValue proto = field(r, ctor, "prototype");
  for (int i = 0; i <= FF_LOADED; i++) {
    om_accessor(r, proto, font_properties[i], font_member, i, i < FF_STATUS);
  }
  om_method(r, proto, "load", font_member, zx_void(), 0);
  ZxValue set = webidl_interface(r, fields, "FontFaceSet");
  link_parent(r, set, class_prototype(r, fields, "EventTarget"));
  ordered_set_prototype(r, set, font_set_member);
  webidl_getter(r, set, "ready", font_set_member, FS_READY);
  webidl_getter(r, set, "status", font_set_member, FS_PENDING);
  om_method(r, set, "load", font_set_member, zx_utf8(r, "load"), 1);
  om_method(r, set, "check", font_set_member, zx_utf8(r, "check"), 1);
  for (int i = 0; i < 3; i++) {
    om_accessor(r, set, font_handlers[i], font_set_member, FS_HANDLERS + i, 1);
  }
  ZxValue listeners = own_fields(r), state = zx_array(r, NULL, FS_COUNT),
          *s = state.heap->items;
  s[0] = zx_array(r, NULL, 0);
  s[1] = zx_array(r, NULL, 0);
  s[2] = s[3] = s[FS_PENDING] = zx_number(0);
  s[FS_READY] = zx_promise_new(r);
  for (int i = 0; i < 3; i++) {
    s[FS_HANDLERS + i] = zx_null();
  }
  ZxValue keys[] = {listeners, host_state(r).heap->items[HOST_FONT_SET_KEY],
                    zx_utf8(r, "Object"), state};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), keys, 4);
  doc->fonts = with_state(r, "FontFaceSet", listeners, set);
  zx_promise_resolve(r, s[FS_READY], doc->fonts);
  webidl_accessor(r, document, "fonts", font_set_member, zx_void());
}

static void animation_globals(ZxRuntime *r, Node *doc, ZxValue fields) {
  ZxValue proto[WA_CLASSES];
  for (int k = 0; k < WA_CLASSES; k++) {
    ZxValue captured[] = {zx_number(k), doc->self};
    ZxValue ctor = zx_native_closure(r, animation_ctor, captured, 2);
    put(r, fields, wa_names[k], ctor);
    give_prototype(r, ctor, zx_utf8(r, wa_names[k]));
    proto[k] = field(r, ctor, "prototype");
    const char *parent = k == WA_ANIMATION                    ? "EventTarget"
                         : k == WA_KEYFRAMES                  ? "AnimationEffect"
                         : k == WA_CSS || k == WA_TRANSITION  ? "Animation"
                         : k == WA_VIEW                       ? "ScrollTimeline"
                         : k == WA_DOCUMENT || k == WA_SCROLL ? "AnimationTimeline"
                                                              : NULL;
    if (parent) {
      link_parent(r, proto[k], class_prototype(r, fields, parent));
      ZxValue pair[] = {ctor, field(r, fields, parent)};
      zx_call(r, zx_builtin(r, ZX_BUILTIN_PARENT_SET), pair, 2);
    }
  }
  om_accessor(r, proto[WA_CSS], "animationName", wa_css_name, WA_CSS, 0);
  om_accessor(r, proto[WA_TRANSITION], "transitionProperty", wa_css_name, WA_TRANSITION,
              0);
  const char *props[] = {"effect",       "timeline",     "id",         "startTime",
                         "currentTime",  "playbackRate", "playState",  "pending",
                         "replaceState", "ready",        "finished",   "onfinish",
                         "oncancel",     "onremove",     "rangeStart", "rangeEnd"};
  for (int i = WA_EFFECT_SLOT; i < WA_CSS_NAME; i++) {
    om_accessor(r, proto[WA_ANIMATION], props[i - WA_EFFECT_SLOT], wa_property, i,
                i <= WA_RATE || i >= WA_ONFINISH);
  }
  const char *ops[] = {"play",   "pause",        "reverse", "finish",
                       "cancel", "commitStyles", "persist", "updatePlaybackRate"};
  for (size_t i = 0; i < sizeof ops / sizeof *ops; i++) {
    om_method(r, proto[WA_ANIMATION], ops[i], wa_method, zx_utf8(r, ops[i]), i == 7);
  }
  const char *methods[] = {"getTiming", "getComputedTiming", "updateTiming",
                           "getKeyframes", "setKeyframes"};
  for (int i = 0; i < 5; i++) {
    om_method(r, proto[i < 3 ? WA_EFFECT : WA_KEYFRAMES], methods[i], wa_effect_method,
              zx_utf8(r, methods[i]), i == 4);
  }
  om_accessor(r, proto[WA_KEYFRAMES], "target", wa_effect_property, WE_TARGET, 1);
  om_accessor(r, proto[WA_KEYFRAMES], "pseudoElement", wa_effect_property, WE_PSEUDO,
              1);
  om_accessor(r, proto[WA_KEYFRAMES], "composite", wa_effect_property, WE_COMPOSITE, 1);
  doc->animations = zx_array(r, NULL, 0);
  doc->animation_time = monotonic_ms() - host_state(r).heap->items[3].number;
  doc->timeline = wa_timeline(r, doc, 0);
  ZxValue element = node_prototype(r, doc, node_class_named("Element")),
          document = node_prototype(r, doc, node_class_named("Document"));
  const char *scroll_props[] = {"axis", "source", "subject", "startOffset",
                                "endOffset"};
  for (int i = 0; i < 5; i++) {
    om_accessor(r, proto[i < 2 ? WA_SCROLL : WA_VIEW], scroll_props[i], wa_scroll_get,
                i, 0);
  }
  om_accessor(r, proto[WA_TIMELINE], "currentTime", wa_clock_get, 0, 0);
  om_accessor(r, document, "timeline", wa_clock_get, 1, 0);
  vt_globals(r, fields, document);
  font_globals(r, doc, fields, document);
  om_method(r, element, "animate", wa_element, zx_boolean(1), 1);
  om_method(r, element, "getAnimations", wa_element, zx_boolean(0), 0);
  om_method(r, document, "getAnimations", wa_element, zx_boolean(0), 0);
  om_method(r, node_prototype(r, doc, node_class_named("ShadowRoot")), "getAnimations",
            wa_element, zx_boolean(0), 0);
}
