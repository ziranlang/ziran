/* Each Window owns a timeline. Keep it ordered by startTime, retaining insertion
 * order on ties, so a lookup from the end also finds the latest named mark. */
static ZxValue timing_json(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)args;
  (void)count;
  ZxValue item = fn.heap->items[0], result = zx_object(r, NULL, NULL, 0);
  const char *names[] = {"timeOrigin", "name",          "entryType",
                         "startTime",  "duration",      "detail",
                         "type",       "redirectCount", "notRestoredReasons"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    ZxValue value = field(r, item, names[i]);
    if (value.type != ZX_VOID) {
      put(r, result, names[i], value);
    }
  }
  return result;
}

static ZxValue timing_entry(ZxRuntime *r, ZxValue prototype, const char *type,
                            ZxValue name, double start, double duration,
                            ZxValue detail) {
  ZxValue entry = zx_object(r, NULL, NULL, 0);
  link_parent(r, entry, prototype);
  define_hidden(r, entry, "name", name, 0);
  define_hidden(r, entry, "entryType", zx_utf8(r, type), 0);
  define_hidden(r, entry, "startTime", zx_number(start), 0);
  define_hidden(r, entry, "duration", zx_number(duration), 0);
  if (detail.type != ZX_VOID) {
    define_hidden(r, entry, "detail", clone_value(r, detail), 0);
  }
  define_hidden(r, entry, "toJSON", zx_native_closure(r, timing_json, &entry, 1), 1);
  return entry;
}

static double timing_number(ZxRuntime *r, ZxValue value) {
  double time = zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMBER), &value, 1).number;
  if (!isfinite(time) || time < 0) {
    dom_exception(r, "TypeError", "expected a finite non-negative time");
  }
  return time;
}

static double timing_endpoint(ZxRuntime *r, ZxValue timeline, ZxValue legacy,
                              ZxValue value) {
  if (value.type == ZX_NUMBER) {
    return timing_number(r, value);
  }
  ZxValue name = zx_text(r, value), mark = zx_utf8(r, "mark");
  /* Legacy timing names resolve on this Window's clock, even when a script
   * shadows the public getter. A missing event has no usable endpoint. */
  ZxValue phase = zx_get(r, legacy, name);
  if (phase.type == ZX_NUMBER) {
    if (!phase.number) {
      dom_exception(r, "InvalidAccessError", "navigation event has no timestamp");
    }
    return phase.number - field(r, legacy, "navigationStart").number;
  }
  for (size_t i = timeline.heap->length; i; i--) {
    ZxValue entry = timeline.heap->items[i - 1];
    if (zx_same_value(field(r, entry, "entryType"), mark) &&
        zx_same_value(field(r, entry, "name"), name)) {
      return field(r, entry, "startTime").number;
    }
  }
  dom_exception(r, "SyntaxError", "unknown performance mark");
}

static ZxValue timing_measure(ZxRuntime *r, ZxValue timeline, ZxValue prototype,
                              double now, ZxValue name, ZxValue options,
                              ZxValue end_mark, ZxValue legacy) {
  ZxValue detail = init_field(r, options, "detail", zx_void());
  ZxValue from = init_field(r, options, "start", zx_void());
  ZxValue to = init_field(r, options, "end", zx_void());
  ZxValue length = init_field(r, options, "duration", zx_void());
  if (from.type != ZX_VOID || to.type != ZX_VOID || length.type != ZX_VOID ||
      detail.type != ZX_VOID) {
    if (end_mark.type != ZX_VOID || (from.type == ZX_VOID && to.type == ZX_VOID) ||
        (from.type != ZX_VOID && to.type != ZX_VOID && length.type != ZX_VOID)) {
      dom_exception(r, "TypeError", "invalid performance measure options");
    }
  } else {
    if (options.type != ZX_VOID && options.type != ZX_OBJECT) {
      from = zx_text(r, options);
    }
    if (end_mark.type != ZX_VOID) {
      to = zx_text(r, end_mark);
    }
  }
  double end = to.type == ZX_VOID ? now : timing_endpoint(r, timeline, legacy, to);
  double start = from.type == ZX_VOID ? 0 : timing_endpoint(r, timeline, legacy, from);
  if (length.type != ZX_VOID) {
    double duration = timing_number(r, length);
    if (from.type == ZX_VOID) {
      start = end - duration;
    } else {
      end = start + duration;
    }
  }
  return timing_entry(r, prototype, "measure", name, start, end - start,
                      detail.type == ZX_VOID ? zx_null() : detail);
}

static void timing_insert(ZxRuntime *r, ZxValue timeline, ZxValue entry) {
  double start = field(r, entry, "startTime").number;
  size_t i = timeline.heap->length;
  push(r, timeline, entry);
  while (i && field(r, timeline.heap->items[i - 1], "startTime").number > start) {
    timeline.heap->items[i] = timeline.heap->items[i - 1];
    i--;
  }
  timeline.heap->items[i] = entry;
}

static ZxValue timing_filter(ZxRuntime *r, ZxValue timeline, ZxValue operation,
                             const ZxValue *args, size_t count) {
  char op[64];
  member_name(operation, op);
  int clear = !strncmp(op, "clear", 5);
  ZxValue name = zx_void(), type = zx_void();
  if (clear) {
    int resources = !strcmp(op, "clearResourceTimings");
    type = zx_utf8(r, resources                   ? "resource"
                      : !strcmp(op, "clearMarks") ? "mark"
                                                  : "measure");
    if (!resources && count && args[0].type != ZX_VOID) {
      name = zx_text(r, args[0]);
    }
  } else if (strcmp(op, "getEntries")) {
    if (!count) {
      dom_exception(r, "TypeError", "missing performance entry filter");
    }
    if (!strcmp(op, "getEntriesByType")) {
      type = zx_text(r, args[0]);
    } else {
      name = zx_text(r, args[0]);
      if (count > 1 && args[1].type != ZX_VOID) {
        type = zx_text(r, args[1]);
      }
    }
  }
  ZxValue result = clear ? zx_void() : zx_array(r, NULL, 0);
  size_t kept = 0;
  for (size_t i = 0; i < timeline.heap->length; i++) {
    ZxValue item = timeline.heap->items[i];
    int match =
        (type.type == ZX_VOID || zx_same_value(type, field(r, item, "entryType"))) &&
        (name.type == ZX_VOID || zx_same_value(name, field(r, item, "name")));
    if (clear && !match) {
      timeline.heap->items[kept++] = item;
    } else if (!clear && match) {
      push(r, result, item);
    }
  }
  if (clear) {
    timeline.heap->length = kept;
  }
  return result;
}

#include "dom_performance_observer.h"

static ZxValue timing_record(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  if (!count) {
    dom_exception(r, "TypeError", "a performance entry needs a name");
  }
  ZxValue *state = fn.heap->items;
  ZxValue timeline = state[0], name = zx_text(r, args[0]);
  ZxValue options = count > 1 ? args[1] : zx_void();
  double now = monotonic_ms() - state[1].number;
  ZxValue entry;
  if (zx_truth(state[3])) {
    entry = timing_measure(r, timeline, state[2], now, name, options,
                           count > 2 ? args[2] : zx_void(), state[5]);
  } else {
    if (options.type != ZX_VOID && options.type != ZX_NULL &&
        options.type != ZX_OBJECT && options.type != ZX_ARRAY &&
        options.type != ZX_FUNCTION && options.type != ZX_USERDATA) {
      dom_exception(r, "TypeError", "expected performance mark options");
    }
    if (zx_get(r, state[5], name).type == ZX_NUMBER) {
      dom_exception(r, "SyntaxError", "reserved performance mark name");
    }
    ZxValue time = init_field(r, options, "startTime", zx_number(now));
    entry = timing_entry(r, state[2], "mark", name, timing_number(r, time), 0,
                         init_field(r, options, "detail", zx_null()));
  }
  /* Calling new PerformanceMark alone does not put it on a timeline. */
  if (timeline.type == ZX_ARRAY) {
    timing_insert(r, timeline, entry);
    timing_publish(r, state[4], entry);
  }
  return entry;
}

/* Keep only the interface constructor constructible, not the two methods. */
static ZxValue mark_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  return timing_record(r, fn, args, count);
}

static ZxValue timing_query(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  ZxValue result = timing_filter(r, fn.heap->items[0], fn.heap->items[1], args, count);
  if (result.type == ZX_ARRAY) { /* Only observers get the largest paints. */
    ZxValue type = zx_utf8(r, "largest-contentful-paint");
    size_t kept = 0;
    for (size_t i = 0; i < result.heap->length; i++) {
      ZxValue entry = result.heap->items[i];
      if (!zx_same_value(field(r, entry, "entryType"), type)) {
        result.heap->items[kept++] = entry;
      }
    }
    result.heap->length = kept;
  }
  return result;
}

/* Adds an ENTRY of the page DOC and tells who observes its type. */
static void timing_add(ZxRuntime *r, Node *doc, ZxValue entry) {
  ZxValue window = field(r, doc->self, "[[performance]]");
  timing_insert(r, window.heap->items[PERF_TIMELINE], entry);
  timing_publish(r, window, entry);
}

/* How many resource entries a page keeps. */
enum { RESOURCE_ROOM = 250 };

static ZxValue resource_room(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  need_arguments(r, "Performance", "setResourceTimingBufferSize", count, 1);
  put(r, fn.heap->items[0], "[[resource room]]", zx_number(webidl_uint32(r, args[0])));
  return zx_void();
}

/* Notes that the page DOC loaded URL for INITIATOR since the time START. */
static void resource_timing(ZxRuntime *r, Node *doc, ZxValue url, const char *initiator,
                            double start, double size, int status) {
  ZxValue window = field(r, doc->self, "[[performance]]");
  ZxValue scheme = url_part(r, url, "protocol");
  if (window.type != ZX_ARRAY || doc->window.type != ZX_USERDATA ||
      (!zx_same_value(scheme, zx_utf8(r, "http:")) &&
       !zx_same_value(scheme, zx_utf8(r, "https:")))) {
    return;
  }
  ZxValue fields = doc->window.heap->items[0].heap->items[1];
  double origin = host_state(r).heap->items[3].number, end = monotonic_ms();
  ZxValue entry =
      timing_entry(r, class_prototype(r, fields, "PerformanceResourceTiming"),
                   "resource", url, start - origin, end - start, zx_void());
  ZxRoots roots = {r->roots, &entry, 1};
  r->roots = &roots;
  static const char *const none[] = {
      "workerStart",     "redirectStart", "redirectEnd",           "domainLookupStart",
      "domainLookupEnd", "connectStart",  "secureConnectionStart", "connectEnd",
      "requestStart",    "responseStart"};
  for (size_t i = 0; i < sizeof none / sizeof *none; i++) {
    define_hidden(r, entry, none[i], zx_number(0), 0);
  }
  define_hidden(r, entry, "initiatorType", zx_utf8(r, initiator), 0);
  define_hidden(r, entry, "nextHopProtocol", zx_utf8(r, ""), 0);
  define_hidden(r, entry, "fetchStart", zx_number(start - origin), 0);
  define_hidden(r, entry, "responseEnd", zx_number(end - origin), 0);
  define_hidden(r, entry, "transferSize", zx_number(status ? size + 300 : 0), 0);
  define_hidden(r, entry, "encodedBodySize", zx_number(size), 0);
  define_hidden(r, entry, "decodedBodySize", zx_number(size), 0);
  define_hidden(r, entry, "responseStatus", zx_number(status), 0);
  define_hidden(r, entry, "serverTiming", zx_array(r, NULL, 0), 0);
  timing_publish(r, window, entry);
  ZxValue room = field(r, doc->self, "[[resource room]]");
  ZxValue timeline = window.heap->items[PERF_TIMELINE], type = zx_utf8(r, "resource");
  double kept = 0;
  for (size_t i = 0; i < timeline.heap->length; i++) {
    kept += zx_same_value(field(r, timeline.heap->items[i], "entryType"), type);
  }
  if (kept < (room.type == ZX_NUMBER ? room.number : RESOURCE_ROOM)) {
    timing_insert(r, timeline, entry);
  } else {
    queue_event(r, field(r, fields, "performance"),
                new_event(r, "Event", "resourcetimingbufferfull"));
  }
  r->roots = roots.parent;
}

static ZxValue performance_now(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)r;
  (void)args;
  (void)count;
  return zx_number(monotonic_ms() - fn.heap->items[0].number);
}

static void performance_globals(ZxRuntime *r, Node *doc, ZxValue fields,
                                DocumentLoad *load) {
  ZxValue start = zx_number(load->start);
  if (doc->self.heap == host_state(r).heap->items[0].heap) {
    host_state(r).heap->items[3] = start; /* Events and frames count from there too. */
  }
  ZxValue timeline = zx_array(r, NULL, 0);
  const char *names[] = {"Performance", "PerformanceEntry", "PerformanceMark",
                         "PerformanceMeasure"};
  ZxValue legacy = load->readings[0] = own_fields(r);
  ZxValue prototypes[4];
  for (int i = 0; i < 4; i++) {
    ZxValue state[] = {zx_void(), start, zx_void(), zx_boolean(0), zx_void(), legacy};
    ZxValue ctor = i == 2 ? zx_native_closure(r, mark_constructor, state, 6)
                          : zx_native_closure(r, illegal_constructor, NULL, 0);
    put(r, fields, names[i], ctor);
    give_prototype(r, ctor, zx_utf8(r, names[i]));
    prototypes[i] = field(r, ctor, "prototype");
    if (i == 2) {
      ctor.heap->items[2] = prototypes[i];
    }
  }
  ZxValue performance =
      with_state(r, "Performance", zx_object(r, NULL, NULL, 0), prototypes[0]);
  put(r, fields, "performance", performance);
  ZxValue observers = timing_observers(r, doc, fields, timeline);
  put(r, doc->self, "[[performance]]", observers);
  for (int i = 0; i < 2; i++) {
    ZxValue state[] = {timeline,      start,     prototypes[2 + i],
                       zx_boolean(i), observers, legacy};
    put(r, performance, i ? "measure" : "mark",
        zx_native_closure(r, timing_record, state, 6));
  }
  push(r, timeline, document_timing(r, doc, fields, performance, load));
  push(r, timeline,
       timing_entry(r, prototypes[1], "visibility-state",
                    field(r, doc->self, "visibilityState"), 0, 0, zx_void()));
  const char *queries[] = {"getEntries", "getEntriesByType", "getEntriesByName",
                           "clearMarks", "clearMeasures",    "clearResourceTimings"};
  for (size_t i = 0; i < sizeof queries / sizeof *queries; i++) {
    ZxValue pair[] = {timeline, zx_utf8(r, queries[i])};
    put(r, performance, queries[i], zx_native_closure(r, timing_query, pair, 2));
  }
  put(r, performance, "setResourceTimingBufferSize",
      zx_native_closure(r, resource_room, &doc->self, 1));
  put(r, performance, "toJSON", zx_native_closure(r, timing_json, &performance, 1));
  put(r, performance, "now", zx_native_closure(r, performance_now, &start, 1));
  define_hidden(r, performance, "timeOrigin", zx_number(load->origin), 0);
}
