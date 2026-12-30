/* Media elements return a new snapshot for every TimeRanges read. The stream
 * player records played intervals and has no buffered or seekable resources. */
static ZxValue range_boundary(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  ZxValue *call = args[1].heap->items;
  ZxValue ranges = webidl_state(r, call[0], HOST_TIME_RANGES_KEY);
  size_t length = ranges.heap->length / 2;
  if (args[0].number < 0) {
    return zx_number((double)length);
  }
  if (args[1].heap->length < 2) {
    dom_exception(r, "TypeError", "range index required");
  }
  size_t index = webidl_uint32(r, call[1]);
  if (index >= length) {
    dom_exception(r, "IndexSizeError", "no such time range");
  }
  return ranges.heap->items[2 * index + (int)args[0].number];
}

static ZxValue ask_player(ZxRuntime *, Node *, const char *, ZxValue, ZxValue, ZxValue);

static ZxValue media_ranges(ZxRuntime *r, Node *node, const char *name) {
  ZxValue played = field(r, node->media, "played");
  ZxValue ranges = zx_array(r, played.heap->items,
                            !strcmp(name, "played") ? played.heap->length : 0);
  if (strcmp(name, "played") && field(r, node->media, "player").type != ZX_VOID) {
    ranges = ask_player(r, node, name, zx_void(), zx_void(), zx_void());
  } else if (strcmp(name, "played") && field(r, node->media, "wave").type != ZX_VOID) {
    push(r, ranges, zx_number(0));
    push(r, ranges, field(r, node->media, "duration"));
  }
  return webidl_instance(r, HOST_TIME_RANGES_KEY, "TimeRanges", ranges,
                         class_prototype(r, class_fields(r), "TimeRanges"));
}

static void media_advance(ZxRuntime *r, Node *node, double position) {
  ZxValue played = field(r, node->media, "played");
  double previous = node->media_time;
  if (position > previous) {
    size_t n = played.heap->length;
    if (n && played.heap->items[n - 1].number == previous) {
      played.heap->items[n - 1] = zx_number(position);
    } else {
      push(r, played, zx_number(previous));
      push(r, played, zx_number(position));
    }
  }
  node->media_time = position;
  ZxValue tracks = media_tracks(r, node);
  for (size_t i = 0; i < tracks.heap->length; i++) {
    update_active_cues(r, tracks.heap->items[i], position);
  }
}

static void media_constants(ZxRuntime *r, ZxValue type, ZxValue proto, int track) {
  const char *states[] = {"HAVE_NOTHING",     "HAVE_METADATA",    "HAVE_CURRENT_DATA",
                          "HAVE_FUTURE_DATA", "HAVE_ENOUGH_DATA", "NETWORK_EMPTY",
                          "NETWORK_IDLE",     "NETWORK_LOADING",  "NETWORK_NO_SOURCE"};
  const char *load[] = {"NONE", "LOADING", "LOADED", "ERROR"};
  for (int i = 0; i < (track ? 4 : 9); i++) {
    const char *key = track ? load[i] : states[i];
    ZxValue v = zx_number(i >= 5 ? i - 5 : i);
    define_hidden(r, type, key, v, 0);
    define_hidden(r, proto, key, v, 0);
  }
}

/* The standalone host has no remote output provider. Attribute restrictions
 * and user activation checks apply before device discovery. */
static ZxValue remote_operation(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  (void)count;
  ZxValue *call = args[1].heap->items;
  Node *node =
      unwrap(webidl_state(r, hidden_state(r, call[0]), HOST_REMOTE_PLAYBACK_KEY));
  char op[64];
  member_name(args[0], op);
  if (!strcmp(op, "state")) {
    return zx_utf8(r, "disconnected");
  }
  int watch = !strcmp(op, "watchAvailability"),
      cancel = !strcmp(op, "cancelWatchAvailability");
  ZxValue promise = zx_promise_new(r);
  if (watch && (args[1].heap->length < 2 || call[1].type != ZX_FUNCTION)) {
    return zx_promise_reject(
        r, promise, dom_error(r, "TypeError", "expected availability callback"));
  }
  if (cancel && args[1].heap->length > 1) {
    (void)webidl_uint32(r, call[1]);
  }
  if (attribute(node, "disableremoteplayback")) {
    return zx_promise_reject(
        r, promise, dom_error(r, "InvalidStateError", "remote playback is disabled"));
  }
  if (cancel && args[1].heap->length < 2) {
    zx_promise_resolve(r, promise, zx_void());
    return promise;
  }
  if (!watch && !cancel && !active_document(r)->transient_activation) {
    return zx_promise_reject(
        r, promise, dom_error(r, "InvalidAccessError", "user activation required"));
  }
  return zx_promise_reject(r, promise,
                           dom_error(r, cancel ? "NotFoundError" : "NotSupportedError",
                                     "no remote playback provider"));
}

static ZxValue remote_playback(ZxRuntime *r, Node *node) {
  ZxValue remote = field(r, node->media, "remote");
  if (remote.type == ZX_VOID) {
    remote = webidl_target(r, HOST_REMOTE_PLAYBACK_KEY, "RemotePlayback", node->self,
                           class_prototype(r, class_fields(r), "RemotePlayback"));
    put(r, remote, "onconnecting", zx_null());
    put(r, remote, "onconnect", zx_null());
    put(r, remote, "ondisconnect", zx_null());
    put(r, node->media, "remote", remote);
  }
  return remote;
}

static ZxValue media_sink(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  Node *node = zx_userdata_data(args[1].heap->items[0], &node_class);
  if (!element_in(node, "audio video")) {
    dom_exception(r, "TypeError", "expected a media element");
  }
  if (!zx_truth(args[0])) {
    return zx_utf8(r, "");
  }
  ZxValue promise = zx_promise_new(r);
  if (args[1].heap->length < 2) {
    return zx_promise_reject(r, promise, dom_error(r, "TypeError", "sink ID required"));
  }
  ZxValue id = exception_text(r, args[1].heap->items[1]);
  if (id.heap->length) {
    return zx_promise_reject(
        r, promise,
        dom_error(r, "SecurityError", "speaker selection has not been granted"));
  }
  zx_promise_resolve(r, promise, zx_void());
  return promise;
}

static void media_settings(ZxRuntime *r, Node *node, const char *name, ZxValue value) {
  if (!strcmp(name, "disableRemotePlayback")) {
    write_attribute(r, node, "disableremoteplayback", zx_utf8(r, ""), !zx_truth(value));
    return;
  }
  if (token_in("muted preservesPitch", name)) {
    value = zx_boolean(zx_truth(value));
  } else {
    double v = webidl_number(r, value).number;
    if (!isfinite(v)) {
      dom_exception(r, "TypeError", "expected a finite media setting");
    }
    if (!strcmp(name, "volume")) {
      if (v < 0 || v > 1) {
        dom_exception(r, "IndexSizeError", "volume must be between zero and one");
      }
    } else if (v != 0 && (v < 0.0625 || v > 16)) {
      dom_exception(r, "NotSupportedError", "unsupported playback rate");
    }
    value = zx_number(v);
  }
  (void)read_media(r, node, "paused");
  if (!zx_same_value(field(r, node->media, name), value)) {
    put(r, node->media, name, value);
    if (strcmp(name, "preservesPitch")) {
      const char *type = token_in("volume muted", name) ? "volumechange" : "ratechange";
      queue_event(r, node->self, new_event(r, "Event", type));
    }
  }
}

static void media_globals(ZxRuntime *r, ZxValue fields) {
  ZxValue error = webidl_interface(r, fields, "MediaError");
  const char *codes[] = {"MEDIA_ERR_ABORTED", "MEDIA_ERR_NETWORK", "MEDIA_ERR_DECODE",
                         "MEDIA_ERR_SRC_NOT_SUPPORTED"};
  for (size_t i = 0; i < sizeof codes / sizeof *codes; i++) {
    define_hidden(r, error, codes[i], zx_number(i + 1), 0);
    define_hidden(r, field(r, fields, "MediaError"), codes[i], zx_number(i + 1), 0);
  }
  ZxValue ranges = webidl_interface(r, fields, "TimeRanges");
  webidl_getter(r, ranges, "length", range_boundary, -1);
  om_method(r, ranges, "start", range_boundary, zx_number(0), 1);
  om_method(r, ranges, "end", range_boundary, zx_number(1), 1);
  ZxValue remote = webidl_interface(r, fields, "RemotePlayback");
  link_parent(r, remote, class_prototype(r, fields, "EventTarget"));
  webidl_accessor(r, remote, "state", remote_operation, zx_utf8(r, "state"));
  const char *ops[] = {"watchAvailability", "cancelWatchAvailability", "prompt"};
  for (int i = 0; i < 3; i++) {
    om_method(r, remote, ops[i], remote_operation, zx_utf8(r, ops[i]), i == 0);
  }
}
