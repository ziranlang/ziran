/* A navigation has one monotonic clock. Its epoch is sampled once so a wall
 * clock adjustment during a request cannot reorder the legacy timestamps.
 * The stack record lives through loading. Only the two traced property stores
 * are retained by scripts, including after a new document replaces the frame. */
typedef struct {
  double start, origin, fetch, lookup, connect, tls, request, response, received;
  size_t body_size;
  int status;
  const char *protocol;
  ZxValue server_timing, readings[2];
  int traversed;
  ZxValue not_restored; /* the blocking details of the document that was left */
} DocumentLoad;

static DocumentLoad begin_document_load(void) {
  struct timespec ts;
  if (clock_gettime(CLOCK_REALTIME, &ts)) {
    zx_error("cannot read navigation time origin");
  }
  return (DocumentLoad){.start = monotonic_ms(),
                        .origin = (double)ts.tv_sec * 1000 + ts.tv_nsec / 1000000.0};
}

static void document_phase(ZxRuntime *r, DocumentLoad *load, const char *name,
                           double time) {
  if (!load) {
    return;
  }
  put(r, load->readings[0], name,
      zx_number(time ? floor(load->origin + time - load->start) : 0));
  put(r, load->readings[1], name, zx_number(time ? time - load->start : 0));
}

/* serverTiming returns a fresh frozen array on each read. The metrics
 * themselves keep their identity across the snapshots. */
static ZxValue navigation_value(ZxRuntime *r, ZxValue value) {
  if (value.type == ZX_ARRAY) {
    return frozen_list(r, zx_array(r, value.heap->items, value.heap->length));
  }
  return value;
}

static ZxValue navigation_attribute(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  (void)fn;
  (void)count;
  ZxValue self = args[1].heap->items[0], *member = args[0].heap->items;
  int key = (int)member[0].number;
  if (key == HOST_PERFORMANCE_KEY) {
    self = hidden_state(r, self); /* Performance already owns its listener registry. */
  }
  return navigation_value(r, zx_get(r, webidl_state(r, self, key), member[1]));
}

static ZxValue navigation_json(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  (void)count;
  ZxValue state = webidl_state(r, args[1].heap->items[0], (int)args[0].number);
  ZxValue result = zx_object(r, NULL, NULL, 0);
  for (size_t i = 0; i < state.heap->length; i++) {
    zx_set(r, result, state.heap->keys[i], navigation_value(r, state.heap->items[i]));
  }
  return result;
}

static void navigation_getter(ZxRuntime *r, ZxValue owner, int key,
                              const char *member) {
  ZxValue info[] = {zx_number(key), zx_utf8(r, member)};
  webidl_accessor(r, owner, member, navigation_attribute, zx_array(r, info, 2));
}

/* Parameters use HTTP tokens or quoted strings. Separators inside quotes
 * belong to the description, and only the first dur and desc count. */
static size_t metric_token(const char *s) {
  return strspn(
      s,
      "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ!#$%&'*+-.^_`|~");
}

static char *metric_value(char *s, size_t *length) {
  if (*s != '"') {
    *length = metric_token(s);
    return s + *length;
  }
  char *out = s, *p = s + 1;
  while (*p && *p != '"') {
    if (*p == '\\' && p[1]) {
      p++;
    }
    *out++ = *p++;
  }
  *length = *p ? (size_t)(out - s) : 0;
  return *p ? p + 1 : p;
}

static ZxValue server_metrics(ZxRuntime *r, ZxValue fields, ZxValue header) {
  ZxValue proto = webidl_interface(r, fields, "PerformanceServerTiming");
  const char *names[] = {"name", "duration", "description"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    navigation_getter(r, proto, HOST_SERVER_TIMING_KEY, names[i]);
  }
  put(r, proto, "toJSON",
      receiver_function(r, navigation_json, zx_number(HOST_SERVER_TIMING_KEY), "toJSON",
                        0));
  ZxValue list = zx_array(r, NULL, 0);
  if (header.type != ZX_STRING) {
    return list;
  }
  char *data = zx_to_utf8(r, header), *p = data;
  while (*p) {
    p += strspn(p, " \t,");
    size_t n = metric_token(p);
    if (!n) {
      break;
    }
    ZxValue name = zx_utf8_bytes(r, p, n), desc = zx_void();
    double duration = 0;
    int have_duration = 0;
    p += n;
    for (;;) {
      p += strcspn(p, ";,");
      if (*p != ';') {
        break;
      }
      p++;
      p += strspn(p, " \t");
      const char *key = p;
      size_t size = metric_token(p);
      p += size;
      p += strspn(p, " \t");
      size_t length = 0;
      char *value = p;
      if (*p == '=') {
        p++;
        value = p + strspn(p, " \t");
        p = metric_value(value, &length);
      }
      if (size == 4 && !strncasecmp(key, "desc", 4) && desc.type == ZX_VOID) {
        desc = zx_utf8_bytes(r, value, length);
      } else if (size == 3 && !strncasecmp(key, "dur", 3) && !have_duration) {
        have_duration = 1;
        char saved = value[length];
        value[length] = 0;
        char *end;
        double number = strtod(value, &end);
        if (end == value + length && isfinite(number)) {
          duration = number;
        }
        value[length] = saved;
      }
    }
    ZxValue state = own_fields(r);
    put(r, state, "name", name);
    put(r, state, "duration", zx_number(duration));
    put(r, state, "description", desc.type == ZX_VOID ? zx_utf8(r, "") : desc);
    push(r, list,
         webidl_instance(r, HOST_SERVER_TIMING_KEY, "PerformanceServerTiming", state,
                         proto));
  }
  free(data);
  return list;
}

static void navigation_accessors(ZxRuntime *r, ZxValue proto, int key, ZxValue state,
                                 ZxValue resource, ZxValue entry) {
  for (size_t i = 0; i < state.heap->length; i++) {
    ZxValue name = state.heap->keys[i], owner = proto;
    char member[64];
    member_name(name, member);
    if (key == HOST_NAVIGATION_ENTRY_KEY) {
      if (token_in("name entryType startTime duration", member)) {
        owner = entry;
      } else if (!token_in("unloadEventStart unloadEventEnd domInteractive "
                           "domContentLoadedEventStart domContentLoadedEventEnd "
                           "domComplete loadEventStart loadEventEnd type redirectCount "
                           "notRestoredReasons",
                           member)) {
        owner = resource;
      }
    }
    navigation_getter(r, owner, key, member);
  }
  if (key != HOST_PERFORMANCE_KEY) {
    put(r, proto, "toJSON",
        receiver_function(r, navigation_json, zx_number(key), "toJSON", 0));
    if (key == HOST_NAVIGATION_ENTRY_KEY) {
      put(r, resource, "toJSON",
          receiver_function(r, navigation_json, zx_number(key), "toJSON", 0));
    }
  }
}

static void navigation_constants(ZxRuntime *r, ZxValue type, ZxValue proto) {
  static const struct {
    const char *name;
    int value;
  } constants[] = {{"TYPE_NAVIGATE", 0},
                   {"TYPE_RELOAD", 1},
                   {"TYPE_BACK_FORWARD", 2},
                   {"TYPE_RESERVED", 255}};

  for (size_t i = 0; i < sizeof constants / sizeof *constants; i++) {
    ZxValue name = zx_utf8(r, constants[i].name);
    ZxValue desc = property_of(r, zx_number(constants[i].value), 0, 1);
    put(r, desc, "configurable", zx_boolean(0));
    define_with(r, type, name, desc);
    define_with(r, proto, name, desc);
  }
}

/* The network provider receives the response synchronously. Inline scripts
 * still run before end-of-body and must see the in-progress navigation. */
static void document_response(ZxRuntime *r, DocumentLoad *load, int complete) {
  ZxValue entry = load->readings[1];
  size_t size = complete ? load->body_size : 0;
  put(r, entry, "encodedBodySize", zx_number((double)size));
  put(r, entry, "decodedBodySize", zx_number((double)size));
  /* Resource Timing reports a fixed 300-byte header allowance on network loads. */
  put(r, entry, "transferSize", zx_number(load->fetch ? (double)size + 300 : 0));
  document_phase(r, load, "responseEnd", complete ? load->received : 0);
}

static ZxValue restore_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  ZxValue *member = args[0].heap->items;
  return zx_get(r, webidl_state(r, args[1].heap->items[0], (int)member[0].number),
                member[1]);
}

static ZxValue restore_json(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  ZxValue state = webidl_state(r, args[1].heap->items[0], (int)args[0].number);
  ZxValue result = zx_object(r, NULL, NULL, 0);
  ZxRoots roots = {r->roots, &result, 1};
  r->roots = &roots;
  for (size_t i = 0; i < state.heap->length; i++) {
    ZxValue value = state.heap->items[i];
    if (value.type == ZX_ARRAY) {
      ZxValue list = zx_array(r, NULL, 0);
      zx_set(r, result, state.heap->keys[i], list);
      for (size_t j = 0; j < value.heap->length; j++) {
        ZxValue item = value.heap->items[j];
        push(r, list, zx_call(r, field(r, item, "toJSON"), NULL, 0));
      }
    } else {
      zx_set(r, result, state.heap->keys[i], value);
    }
  }
  r->roots = roots.parent;
  return result;
}

static void restore_interface(ZxRuntime *r, ZxValue fields, const char *name, int key,
                              const char *const *members) {
  ZxValue proto = webidl_interface(r, fields, name);
  for (; *members; members++) {
    ZxValue info[] = {zx_number(key), zx_utf8(r, *members)};
    webidl_accessor(r, proto, *members, restore_member, zx_array(r, info, 2));
  }
  put(r, proto, "toJSON",
      receiver_function(r, restore_json, zx_number(key), "toJSON", 0));
}

/* The page sees objects of its own window for what blocking_details() collected. */
static ZxValue not_restored_reasons(ZxRuntime *r, ZxValue fields, ZxValue details) {
  static const char *const members[] = {"src", "id", "url", "name"};
  ZxValue state = own_fields(r), reasons = field(r, details, "reasons"),
          children = field(r, details, "children");
  ZxValue live[] = {state, zx_null(), zx_null()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  for (size_t i = 0; i < sizeof members / sizeof *members; i++) {
    put(r, state, members[i], field(r, details, members[i]));
  }
  if (reasons.type == ZX_ARRAY) {
    live[1] = zx_array(r, NULL, 0);
    for (size_t i = 0; i < reasons.heap->length; i++) {
      ZxValue reason = own_fields(r);
      put(r, reason, "reason", reasons.heap->items[i]);
      push(r, live[1],
           webidl_instance(r, HOST_RESTORE_DETAIL_KEY, "NotRestoredReasonDetails",
                           reason,
                           class_prototype(r, fields, "NotRestoredReasonDetails")));
    }
    live[1] = frozen_list(r, live[1]);
  }
  if (children.type == ZX_ARRAY) {
    live[2] = zx_array(r, NULL, 0);
    for (size_t i = 0; i < children.heap->length; i++) {
      push(r, live[2], not_restored_reasons(r, fields, children.heap->items[i]));
    }
    live[2] = frozen_list(r, live[2]);
  }
  put(r, state, "reasons", live[1]);
  put(r, state, "children", live[2]);
  r->roots = roots.parent;
  return webidl_instance(r, HOST_RESTORE_KEY, "NotRestoredReasons", state,
                         class_prototype(r, fields, "NotRestoredReasons"));
}

static ZxValue document_timing(ZxRuntime *r, Node *doc, ZxValue fields,
                               ZxValue performance, DocumentLoad *load) {
  ZxValue timing = webidl_interface(r, fields, "PerformanceTiming");
  ZxValue navigation = webidl_interface(r, fields, "PerformanceNavigation");
  ZxValue resource = webidl_interface(r, fields, "PerformanceResourceTiming");
  ZxValue proto = webidl_interface(r, fields, "PerformanceNavigationTiming");
  navigation_constants(r, field(r, fields, "PerformanceNavigation"), navigation);
  ZxValue legacy = load->readings[0];
  ZxValue entry = load->readings[1] = own_fields(r);
  ZxValue kept[] = {legacy, entry, own_fields(r), own_fields(r)};
  ZxRoots roots = {r->roots, kept, 4};
  r->roots = &roots;
  ZxValue summary = kept[2], aliases = kept[3];
  static const char *const restore[] = {"src",     "id",       "url", "name",
                                        "reasons", "children", NULL},
                           *const detail[] = {"reason", NULL};
  restore_interface(r, fields, "NotRestoredReasons", HOST_RESTORE_KEY, restore);
  restore_interface(r, fields, "NotRestoredReasonDetails", HOST_RESTORE_DETAIL_KEY,
                    detail);
  put(r, summary, "type", zx_number(load->traversed ? 2 : 0));
  put(r, summary, "redirectCount", zx_number(0));
  put(r, legacy, "navigationStart", zx_number(floor(load->origin)));
  put(r, legacy, "domLoading",
      zx_number(
          floor(load->origin + (load->fetch ? load->received - load->start : 0))));
  put(r, entry, "name", document_url(r, doc));
  put(r, entry, "entryType", zx_utf8(r, "navigation"));
  put(r, entry, "startTime", zx_number(0));
  put(r, entry, "duration", zx_number(0));
  put(r, entry, "type", zx_utf8(r, load->traversed ? "back_forward" : "navigate"));
  put(r, entry, "redirectCount", zx_number(0));
  put(r, entry, "notRestoredReasons",
      load->not_restored.type == ZX_OBJECT
          ? not_restored_reasons(r, fields, load->not_restored)
          : zx_null());
  put(r, entry, "initiatorType", zx_utf8(r, "navigation"));
  put(r, entry, "nextHopProtocol", zx_utf8(r, load->protocol ? load->protocol : ""));
  put(r, entry, "workerStart", zx_number(0));
  put(r, entry, "responseStatus", zx_number(load->status));
  document_response(r, load, 0);
  put(r, entry, "serverTiming", server_metrics(r, fields, load->server_timing));
  document_phase(r, load, "fetchStart", load->fetch);
  document_phase(r, load, "domainLookupStart", load->fetch);
  document_phase(r, load, "domainLookupEnd", load->lookup);
  document_phase(r, load, "connectStart", load->lookup);
  document_phase(r, load, "secureConnectionStart", load->tls ? load->connect : 0);
  document_phase(r, load, "connectEnd", load->tls ? load->tls : load->connect);
  document_phase(r, load, "requestStart", load->request);
  document_phase(r, load, "responseStart", load->response);
  /* No prior document unload, HTTP redirect or completed load event at creation. */
  const char *pending[] = {"unloadEventStart",
                           "unloadEventEnd",
                           "redirectStart",
                           "redirectEnd",
                           "domInteractive",
                           "domContentLoadedEventStart",
                           "domContentLoadedEventEnd",
                           "domComplete",
                           "loadEventStart",
                           "loadEventEnd"};
  for (size_t i = 0; i < sizeof pending / sizeof *pending; i++) {
    document_phase(r, load, pending[i], 0);
  }
  navigation_accessors(r, timing, HOST_LEGACY_TIMING_KEY, legacy, zx_void(), zx_void());
  navigation_accessors(r, navigation, HOST_LEGACY_NAVIGATION_KEY, summary, zx_void(),
                       zx_void());
  navigation_accessors(r, proto, HOST_NAVIGATION_ENTRY_KEY, entry, resource,
                       class_prototype(r, fields, "PerformanceEntry"));
  put(r, aliases, "timing",
      webidl_instance(r, HOST_LEGACY_TIMING_KEY, "PerformanceTiming", legacy, timing));
  put(r, aliases, "navigation",
      webidl_instance(r, HOST_LEGACY_NAVIGATION_KEY, "PerformanceNavigation", summary,
                      navigation));
  ZxValue args[] = {hidden_state(r, performance),
                    host_state(r).heap->items[HOST_PERFORMANCE_KEY],
                    zx_utf8(r, "Performance"), aliases};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), args, 4);
  navigation_accessors(r, class_prototype(r, fields, "Performance"),
                       HOST_PERFORMANCE_KEY, aliases, zx_void(), zx_void());
  ZxValue result = webidl_instance(r, HOST_NAVIGATION_ENTRY_KEY,
                                   "PerformanceNavigationTiming", entry, proto);
  r->roots = roots.parent;
  return result;
}

/* Inline frame scripts run in their own document. Restore the caller even
 * when a load listener throws or replaces the frame's active document. */
static void document_load_event(ZxRuntime *r, Node *doc, ZxValue target,
                                const char *type) {
  ZxValue *active = host_state(r).heap->items;
  ZxValue keep[] = {active[0], target, zx_void()};
  ZxRoots roots = {r->roots, keep, 3};
  r->roots = &roots;
  active[0] = doc->self;
  keep[2] = new_event(r, "Event", type);
  if (!strcmp(type, "DOMContentLoaded")) {
    set_part(r, keep[2], "bubbles", zx_boolean(1));
  }
  ZxValue error;
  int ok = zx_protected_call(r, zx_native_closure(r, event_task, keep + 1, 2), NULL, 0,
                             &error);
  active[0] = keep[0];
  r->roots = roots.parent;
  if (!ok) {
    script_error(r, doc, error);
  }
}

static void finish_document_load(ZxRuntime *r, Node *doc, DocumentLoad *load) {
  if (doc->window.type != ZX_USERDATA || doc->stream.type == ZX_STRING) {
    return;
  }
  if (load) {
    document_response(r, load, 1);
  }
  doc->load_phase = 2;
  document_phase(r, load, "domInteractive", monotonic_ms());
  document_load_event(r, doc, doc->self, "readystatechange");
  if (doc->window.type != ZX_USERDATA || doc->stream.type == ZX_STRING) {
    return;
  }
  document_phase(r, load, "domContentLoadedEventStart", monotonic_ms());
  document_load_event(r, doc, doc->self, "DOMContentLoaded");
  document_phase(r, load, "domContentLoadedEventEnd", monotonic_ms());
  if (doc->window.type != ZX_USERDATA || doc->stream.type == ZX_STRING) {
    return;
  }
  doc->load_phase = 0;
  document_phase(r, load, "domComplete", monotonic_ms());
  document_load_event(r, doc, doc->self, "readystatechange");
  if (doc->window.type != ZX_USERDATA || doc->stream.type == ZX_STRING) {
    return;
  }
  document_phase(r, load, "loadEventStart", monotonic_ms());
  document_load_event(r, doc, doc->window, "load");
  double end = monotonic_ms();
  document_phase(r, load, "loadEventEnd", end);
  if (load) {
    put(r, load->readings[1], "duration", zx_number(end - load->start));
  }
}

static void stop_stream_load(ZxRuntime *r, Node *doc) {
  document_load_event(r, doc, doc->self, "readystatechange");
}

// Reopening the document does not start a new network navigation.
static void finish_stream_load(ZxRuntime *r, Node *doc) {
  if (doc->window.type == ZX_USERDATA) {
    finish_document_load(r, doc, NULL);
  } else {
    doc->load_phase = 0;
  }
}
