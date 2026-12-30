/* A Window owns its timeline, observer registrations and delivery task. The
 * observer's queue is in recording order, even when marks are backdated. */
enum {
  PERF_DOCUMENT,
  PERF_TIMELINE,
  PERF_REGISTERED,
  PERF_PENDING,
  PERF_LIST_PROTO,
  PERF_FIELDS
};

enum { PO_WINDOW, PO_CALLBACK, PO_MODE, PO_TYPES, PO_QUEUE, PO_FIELDS };

enum { PO_OBSERVE, PO_DISCONNECT, PO_TAKE };

static const char *const observed_types[] = {
    "largest-contentful-paint", "mark", "measure", "navigation", "paint", "resource",
    "visibility-state"};

static ZxValue library_value(ZxRuntime *, Node *, const char *);

static unsigned timing_type(ZxRuntime *r, ZxValue type) {
  for (size_t i = 0; i < sizeof observed_types / sizeof *observed_types; i++) {
    if (zx_same_value(type, zx_utf8(r, observed_types[i]))) {
      return 1u << i;
    }
  }
  return 0;
}

static ZxValue timing_state(ZxRuntime *r, ZxValue object, int key) {
  ZxValue keys[] = {object, host_state(r).heap->items[key]};
  ZxValue value = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2);
  if (value.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Illegal performance observer invocation");
  }
  return value;
}

static ZxValue timing_observer_ctor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "PerformanceObserver requires new");
}

static ZxValue construct_timing_observer(ZxRuntime *r, ZxValue ctor, ZxValue args) {
  if (!args.heap->length || args.heap->items[0].type != ZX_FUNCTION) {
    dom_exception(r, "TypeError", "Expected a PerformanceObserver callback");
  }
  ZxValue slots[] = {ctor.heap->items[0], args.heap->items[0], zx_number(0),
                     zx_number(0), zx_array(r, NULL, 0)};
  ZxValue init[] = {zx_void(), host_state(r).heap->items[HOST_TIMING_KEY],
                    zx_utf8(r, "PerformanceObserver"), zx_array(r, slots, PO_FIELDS),
                    field(r, ctor, "prototype")};
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), init, 5);
}

static ZxValue timing_list_query(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)fn;
  (void)count;
  ZxValue call = args[1];
  ZxValue list = timing_state(r, call.heap->items[0], HOST_TIMING_LIST_KEY);
  return timing_filter(r, list, args[0], call.heap->items + 1, call.heap->length - 1);
}

static ZxValue timing_notify(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  return zx_call_this(r, fn.heap->items[0], args[1], args, count);
}

static ZxValue timing_deliver(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)args;
  (void)count;
  ZxValue *window = fn.heap->items[0].heap->items, registered = window[PERF_REGISTERED];
  window[PERF_PENDING] = zx_boolean(0);
  /* A callback can disconnect another observer or add records for it. Snapshot
   * the recipients now, but drain each queue just before invoking its owner. */
  ZxValue live[3] = {zx_array(r, registered.heap->items, registered.heap->length)};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  for (size_t i = 0; i < live[0].heap->length; i++) {
    ZxValue observer = live[0].heap->items[i];
    ZxValue *slots = timing_state(r, observer, HOST_TIMING_KEY).heap->items;
    ZxValue queue = slots[PO_QUEUE];
    if (!queue.heap->length) {
      continue;
    }
    live[1] = zx_array(r, NULL, 0);
    for (size_t j = 0; j < queue.heap->length; j++) {
      timing_insert(r, live[1], queue.heap->items[j]);
    }
    queue.heap->length = 0;
    ZxValue init[] = {zx_void(), host_state(r).heap->items[HOST_TIMING_LIST_KEY],
                      zx_utf8(r, "PerformanceObserverEntryList"), live[1],
                      window[PERF_LIST_PROTO]};
    live[2] = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), init, 5);
    ZxValue pair[] = {live[2], observer}, error;
    ZxValue invoke = zx_native_closure(r, timing_notify, &slots[PO_CALLBACK], 1);
    if (!zx_protected_call(r, invoke, pair, 2, &error) &&
        !error_taken(r, unwrap(window[PERF_DOCUMENT]), error)) {
      zx_async_call(r, zx_native_closure(r, mutation_throw, &error, 1), NULL, 0);
    }
  }
  r->roots = roots.parent;
  return zx_void();
}

static void timing_enqueue(ZxRuntime *r, ZxValue *slots, ZxValue entry) {
  push(r, slots[PO_QUEUE], entry);
  ZxValue *window = slots[PO_WINDOW].heap->items;
  if (!zx_truth(window[PERF_PENDING])) {
    window[PERF_PENDING] = zx_boolean(1);
    document_task(r, window[PERF_DOCUMENT],
                  zx_native_closure(r, timing_deliver, &slots[PO_WINDOW], 1),
                  zx_array(r, NULL, 0), 0, 0, 0);
  }
}

static void timing_publish(ZxRuntime *r, ZxValue window, ZxValue entry) {
  ZxValue list = window.heap->items[PERF_REGISTERED];
  if (!list.heap->length) {
    return;
  }
  unsigned type = timing_type(r, field(r, entry, "entryType"));
  for (size_t i = 0; i < list.heap->length; i++) {
    ZxValue *slots = timing_state(r, list.heap->items[i], HOST_TIMING_KEY).heap->items;
    if ((unsigned)slots[PO_TYPES].number & type) {
      timing_enqueue(r, slots, entry);
    }
  }
}

static ZxValue timing_observer_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                      size_t count) {
  (void)fn;
  (void)count;
  ZxValue call = args[1], observer = call.heap->items[0];
  ZxValue *slots = timing_state(r, observer, HOST_TIMING_KEY).heap->items;
  ZxValue *window = slots[PO_WINDOW].heap->items, list = window[PERF_REGISTERED],
          queue = slots[PO_QUEUE];
  int op = (int)args[0].number;
  if (op == PO_TAKE) {
    slots[PO_QUEUE] = zx_array(r, NULL, 0);
    return queue;
  }
  if (op == PO_DISCONNECT) {
    for (size_t i = 0; i < list.heap->length; i++) {
      if (zx_same_value(list.heap->items[i], observer)) {
        remove_index(list, i);
        break;
      }
    }
    slots[PO_TYPES] = zx_number(0);
    queue.heap->length = 0;
    return zx_void();
  }
  ZxValue options = call.heap->length > 1 ? call.heap->items[1] : zx_void();
  int buffered = zx_truth(init_field(r, options, "buffered", zx_boolean(0)));
  ZxValue types = init_field(r, options, "entryTypes", zx_void());
  unsigned mask = 0;
  if (types.type != ZX_VOID) {
    if (types.type != ZX_ARRAY) {
      if (!webidl_object(types) ||
          zx_get(r, types, well_known(r, "iterator")).type != ZX_FUNCTION) {
        dom_exception(r, "TypeError", "Expected a sequence of entry types");
      }
      types = zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), &types, 1);
    }
    for (size_t i = 0; i < types.heap->length; i++) {
      mask |= timing_type(r, zx_text(r, types.heap->items[i]));
    }
  }
  ZxValue type = init_field(r, options, "type", zx_void());
  if (type.type != ZX_VOID) {
    type = zx_text(r, type);
  }
  if ((type.type == ZX_VOID) == (types.type == ZX_VOID)) {
    dom_exception(r, "TypeError", "Specify either type or entryTypes");
  }
  int mode = types.type == ZX_VOID ? 1 : 2;
  if (slots[PO_MODE].number && slots[PO_MODE].number != mode) {
    dom_exception(r, "InvalidModificationError", "Cannot change the observation mode");
  }
  slots[PO_MODE] = zx_number(mode);
  if (mode == 1) {
    mask = timing_type(r, type);
  }
  if (!mask) {
    return zx_void();
  }
  if (!slots[PO_TYPES].number) {
    push(r, list, observer);
  }
  if (mode == 1) {
    mask |= (unsigned)slots[PO_TYPES].number;
  }
  slots[PO_TYPES] = zx_number(mask);
  if (mask & (timing_type(r, zx_utf8(r, "paint")) |
              timing_type(r, zx_utf8(r, "largest-contentful-paint")))) {
    zx_call(r, library_value(r, unwrap(window[PERF_DOCUMENT]), "_watchPaint"), NULL, 0);
  }
  if (mode == 1 && buffered) {
    ZxValue timeline = window[PERF_TIMELINE];
    for (size_t i = 0; i < timeline.heap->length; i++) {
      ZxValue entry = timeline.heap->items[i];
      if (zx_same_value(type, field(r, entry, "entryType"))) {
        timing_enqueue(r, slots, entry);
      }
    }
  }
  return zx_void();
}

static ZxValue timing_observers(ZxRuntime *r, Node *doc, ZxValue fields,
                                ZxValue timeline) {
  ZxValue list = zx_native_closure(r, illegal_constructor, NULL, 0);
  put(r, fields, "PerformanceObserverEntryList", list);
  give_prototype(r, list, zx_utf8(r, "PerformanceObserverEntryList"));
  ZxValue proto = field(r, list, "prototype");
  const char *queries[] = {"getEntries", "getEntriesByType", "getEntriesByName"};
  for (int i = 0; i < 3; i++) {
    put(r, proto, queries[i],
        receiver_function(r, timing_list_query, zx_utf8(r, queries[i]), queries[i],
                          i != 0));
  }
  ZxValue parts[] = {doc->self, timeline, zx_array(r, NULL, 0), zx_boolean(0), proto};
  ZxValue window = zx_array(r, parts, PERF_FIELDS);
  ZxValue ctor = zx_native_closure(r, timing_observer_ctor, &window, 1);
  put(r, fields, "PerformanceObserver", ctor);
  give_prototype(r, ctor, zx_utf8(r, "PerformanceObserver"));
  proto = field(r, ctor, "prototype");
  const char *methods[] = {"observe", "disconnect", "takeRecords"};
  for (int i = 0; i < 3; i++) {
    put(r, proto, methods[i],
        receiver_function(r, timing_observer_method, zx_number(i), methods[i], 0));
  }
  ZxValue supported = zx_array(r, NULL, 0);
  for (size_t i = 0; i < sizeof observed_types / sizeof *observed_types; i++) {
    push(r, supported, zx_utf8(r, observed_types[i]));
  }
  define_hidden(r, ctor, "supportedEntryTypes", frozen_list(r, supported), 0);
  return window;
}
