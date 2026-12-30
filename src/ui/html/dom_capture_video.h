/* Playback of a live canvas stream. A draw schedules at most one presentation
 * per consumer per frame interval. Idle sources never keep the task pump alive. */
static double video_now(ZxRuntime *r) {
  return monotonic_ms() - host_state(r).heap->items[3].number;
}

static void settle_play(ZxRuntime *r, Node *node, const char *failure) {
  ZxValue promises = field(r, node->media, "playPromises");
  if (promises.type != ZX_ARRAY) {
    return;
  }
  put(r, node->media, "playPromises", zx_void());
  for (size_t i = 0; i < promises.heap->length; i++) {
    ZxValue promise = promises.heap->items[i];
    if (failure) {
      zx_promise_reject(
          r, promise,
          make_exception(r, zx_utf8(r, "Playback interrupted"), zx_utf8(r, failure)));
    } else {
      zx_promise_resolve(r, promise, zx_void());
    }
  }
}

static int media_playable(ZxRuntime *r, Node *node) {
  return field(r, node->media, "wave").type != ZX_VOID ||
         field(r, node->media, "player").type != ZX_VOID;
}

static void disconnect_capture(ZxRuntime *r, Node *node) {
  ZxValue media = node->media, data = field(r, media, "capture");
  if (data.type == ZX_OBJECT) {
    Node *owner = unwrap(field(r, data, "canvas"));
    Canvas *source = zx_userdata_data(owner->canvas, &canvas_class);
    ZxValue players = source->players;
    for (size_t i = 0; i < players.heap->length; i++) {
      if (zx_same_value(players.heap->items[i], node->self)) {
        remove_index(players, i);
        break;
      }
    }
  }
  ZxValue scheduled = field(r, media, "scheduled");
  if (scheduled.type == ZX_FUNCTION) {
    ZxValue queue = host_state(r).heap->items[1];
    for (size_t i = 0; i < queue.heap->length; i++) {
      if (zx_same_value(queue.heap->items[i].heap->items[TASK_CALLBACK], scheduled)) {
        remove_index(queue, i);
        break;
      }
    }
  }
  put(r, media, "capture", zx_void());
  put(r, media, "scheduled", zx_void());
}

static void pause_capture(ZxRuntime *r, Node *node) {
  disconnect_capture(r, node);
  put(r, node->media, "output", zx_void());
  put(r, node->media, "paused", zx_boolean(1));
  settle_play(r, node, "AbortError");
}

static void video_source(ZxRuntime *r, Node *node, ZxValue value) {
  if (value.type != ZX_NULL && value.type != ZX_VOID) {
    (void)media_private(r, value, HOST_MEDIA_STREAM_KEY);
  }
  (void)read_media(r, node, "paused");
  pause_capture(r, node);
  clear_wave(r, node);
  ZxValue media = node->media;
  media_emptied(r, node);
  put(r, media, "loadId", zx_number(field(r, media, "loadId").number + 1));
  replace_video_tracks(
      r, node,
      value.type == ZX_OBJECT
          ? field(r, media_private(r, value, HOST_MEDIA_STREAM_KEY), "tracks")
          : zx_void());
  put(r, media, "srcObject", value.type == ZX_VOID ? zx_null() : value);
  put(r, media, "frame", zx_void());
  put(r, media, "presented", zx_number(0));
  put(r, media, "played", zx_array(r, NULL, 0));
  put(r, media, "ended", zx_boolean(0));
  put(r, media, "readyState", zx_number(0));
  put(r, media, "networkState", zx_number(value.type == ZX_OBJECT ? 2 : 0));
  put(r, media, "duration", zx_number(NAN));
  put(r, media, "error", zx_null());
  node->media_time = 0;
}

/* Tells who waits for the picture FRAME of NODE. */
static void video_callbacks(ZxRuntime *r, Node *node, ZxValue frame, double now,
                            double ordinal) {
  ZxValue media = node->media, callbacks = field(r, media, "callbacks");
  Canvas *bitmap = zx_userdata_data(frame, &canvas_class);
  if (callbacks.type != ZX_ARRAY || !callbacks.heap->length) {
    return;
  }
  /* A callback may cancel another callback or request the next frame. */
  double last = field(r, media, "nextCallback").number;
  while (callbacks.heap->length &&
         callbacks.heap->items[0].heap->items[0].number <= last) {
    ZxValue cb = callbacks.heap->items[0].heap->items[1];
    remove_index(callbacks, 0);
    ZxValue metadata = zx_object(r, NULL, NULL, 0);
    put(r, metadata, "width", zx_number(bitmap->width));
    put(r, metadata, "height", zx_number(bitmap->height));
    put(r, metadata, "presentationTime", zx_number(now));
    put(r, metadata, "expectedDisplayTime", zx_number(now));
    put(r, metadata, "presentedFrames", zx_number(ordinal));
    put(r, metadata, "mediaTime", zx_number(node->media_time));
    ZxValue values[] = {zx_number(video_now(r)), metadata};
    zx_call(r, cb, values, 2);
    if (!zx_same_value(frame, field(r, media, "frame"))) {
      break;
    }
  }
}

static ZxValue present_capture(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)args;
  (void)count;
  Node *node = unwrap(fn.heap->items[0]);
  ZxValue media = node->media;
  if (!zx_same_value(field(r, media, "scheduled"), fn)) {
    return zx_void();
  }
  put(r, media, "scheduled", zx_void());
  ZxValue data = field(r, media, "capture");
  if (data.type != ZX_OBJECT || zx_truth(field(r, data, "ended"))) {
    pause_capture(r, node);
    return zx_void();
  }
  double rate = field(r, field(r, data, "settings"), "frameRate").number;
  ZxValue frame = field(r, data, "frame");
  if (rate > 0 || frame.type == ZX_VOID) {
    frame = canvas_frame(r, data);
  }
  Canvas *bitmap = zx_userdata_data(frame, &canvas_class);
  if (!bitmap) {
    return zx_void();
  }
  put(r, media, "frame", frame);
  double now = video_now(r), ordinal = field(r, media, "presented").number + 1;
  put(r, media, "presented", zx_number(ordinal));
  put(r, media, "lastFrame", zx_number(now));
  put(r, media, "readyState", zx_number(4));
  put(r, media, "networkState", zx_number(1));
  put(r, media, "duration", zx_number(INFINITY));
  media_advance(r, node, (now - field(r, media, "epoch").number) / 1000);
  if (ordinal == 1) {
    const char *events[] = {"durationchange", "resize", "loadedmetadata", "loadeddata",
                            "canplay"};
    for (size_t i = 0; i < sizeof events / sizeof *events; i++) {
      dispatch_event(r, node->self, new_event(r, "Event", events[i]));
      if (!zx_same_value(data, field(r, media, "capture"))) {
        return zx_void();
      }
    }
  }
  if (field(r, media, "playPromises").type == ZX_ARRAY) {
    dispatch_event(r, node->self, new_event(r, "Event", "playing"));
    if (!zx_same_value(data, field(r, media, "capture"))) {
      return zx_void();
    }
  }
  settle_play(r, node, NULL);
  if (ordinal == 1) {
    queue_event(r, node->self, new_event(r, "Event", "canplaythrough"));
  }
  video_callbacks(r, node, frame, now, ordinal);
  return zx_void();
}

static void schedule_capture(ZxRuntime *r, Node *node, int request) {
  ZxValue media = node->media, data = field(r, media, "capture");
  if (data.type != ZX_OBJECT || field(r, media, "scheduled").type != ZX_VOID) {
    return;
  }
  double rate = field(r, field(r, data, "settings"), "frameRate").number;
  if (!request && !rate) {
    return;
  }
  ZxValue last = field(r, media, "lastFrame");
  double delay = rate && last.type == ZX_NUMBER
                     ? fmax(0, last.number + 1000 / rate - video_now(r))
                     : 0;
  ZxValue fn = zx_native_closure(r, present_capture, &node->self, 1);
  put(r, media, "scheduled", fn);
  queue_task(r, fn, zx_array(r, NULL, 0), delay, 0, 0);
}

static void canvas_changed(ZxRuntime *r, Canvas *canvas, ZxValue requested) {
  ZxValue players = canvas->players;
  if (players.type != ZX_ARRAY) {
    return;
  }
  for (size_t i = players.heap->length; i > 0; i--) {
    Node *node = unwrap(players.heap->items[i - 1]);
    ZxValue data = field(r, node->media, "capture");
    if (requested.type == ZX_OBJECT && !zx_same_value(data, requested)) {
      continue;
    }
    if (zx_truth(field(r, data, "ended"))) {
      put(r, node->media, "ended", zx_boolean(1));
      pause_capture(r, node);
      fire_event(r, node, "onended", 0, 0);
    } else {
      schedule_capture(r, node, requested.type == ZX_OBJECT);
    }
  }
}

static void select_capture(ZxRuntime *r, Node *node, ZxValue track) {
  ZxValue media = node->media;
  if (zx_truth(field(r, media, "paused"))) {
    return;
  }
  disconnect_capture(r, node);
  if (track.type == ZX_VOID) {
    return;
  }
  ZxValue data = track_data(r, track);
  if (zx_truth(field(r, data, "ended"))) {
    return;
  }
  Canvas *canvas = canvas_source(r, field(r, data, "canvas"));
  if (canvas->players.type != ZX_ARRAY) {
    canvas->players = zx_array(r, NULL, 0);
  }
  push(r, canvas->players, node->self);
  put(r, media, "capture", data);
  put(r, media, "epoch", zx_number(video_now(r) - 1000 * node->media_time));
  put(r, media, "lastFrame", zx_void());
  schedule_capture(r, node, 1);
}

static ZxValue play_capture(ZxRuntime *r, Node *node) {
  ZxValue media = node->media, promise = zx_promise_new(r);
  ZxValue promises = field(r, media, "playPromises");
  if (promises.type != ZX_ARRAY) {
    promises = zx_array(r, NULL, 0);
    put(r, media, "playPromises", promises);
  }
  push(r, promises, promise);
  if (!zx_truth(field(r, media, "paused"))) {
    if (field(r, media, "frame").type == ZX_USERDATA ||
        field(r, media, "wave").type != ZX_VOID) {
      settle_play(r, node, NULL);
    }
    return promise;
  }
  put(r, media, "paused", zx_boolean(0));
  queue_event(r, node->self, new_event(r, "Event", "play"));
  if (field(r, media, "readyState").number < 3) {
    queue_event(r, node->self, new_event(r, "Event", "waiting"));
  }
  if (media_playable(r, node)) {
    start_wave(r, node);
    return promise;
  }
  if (field(r, media, "networkState").number == 3 &&
      field(r, media, "error").type == ZX_NULL && attribute(node, "src")) {
    return promise;
  }
  ZxValue tracks = field(r, media, "videoTracks");
  for (size_t i = 0; i < tracks.heap->length; i++) {
    ZxValue track = tracks.heap->items[i];
    if (zx_truth(field(r, track, "selected"))) {
      select_capture(r, node, track.heap->items[0].heap->items[1]);
      return promise;
    }
  }
  if (attribute(node, "src") || field(r, media, "error").type == ZX_OBJECT) {
    settle_play(r, node, "NotSupportedError");
    put(r, media, "paused", zx_boolean(1));
  }
  return promise;
}

static ZxValue quality_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  ZxValue state = webidl_state(r, args[1].heap->items[0], HOST_VIDEO_QUALITY_KEY);
  return state.heap->items[(int)args[0].number];
}

static ZxValue video_operation(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  Node *node = unwrap(fn.heap->items[0]);
  ZxValue media = node->media;
  char name[64];
  member_name(fn.heap->items[1], name);
  if (!strcmp(name, "play")) {
    return play_capture(r, node);
  }
  if (!strcmp(name, "pause")) {
    int playing = !zx_truth(field(r, media, "paused"));
    pause_capture(r, node);
    if (playing) {
      queue_event(r, node->self, new_event(r, "Event", "timeupdate"));
      queue_event(r, node->self, new_event(r, "Event", "pause"));
    }
    return zx_void();
  }
  if (!strcmp(name, "getVideoPlaybackQuality")) {
    /* Canvas frames are rasterized directly, without a lossy decode stage. */
    ZxValue values[] = {zx_number(video_now(r)), field(r, media, "presented"),
                        zx_number(0), zx_number(0)};
    const char *type = "VideoPlaybackQuality";
    return webidl_instance(r, HOST_VIDEO_QUALITY_KEY, type, zx_array(r, values, 4),
                           class_prototype(r, class_fields(r), type));
  }
  if (!count) {
    dom_exception(r, "TypeError", "missing video callback or handle");
  }
  ZxValue list = field(r, media, "callbacks");
  if (!strcmp(name, "cancelVideoFrameCallback")) {
    double id = webidl_uint32(r, args[0]);
    for (size_t i = 0; list.type == ZX_ARRAY && i < list.heap->length; i++) {
      if (list.heap->items[i].heap->items[0].number == id) {
        remove_index(list, i);
        break;
      }
    }
    return zx_void();
  }
  if (args[0].type != ZX_FUNCTION) {
    dom_exception(r, "TypeError", "expected video frame callback");
  }
  if (list.type != ZX_ARRAY) {
    list = zx_array(r, NULL, 0);
    put(r, media, "callbacks", list);
  }
  ZxValue id = zx_number(field(r, media, "nextCallback").number + 1);
  put(r, media, "nextCallback", id);
  ZxValue pair[] = {id, args[0]};
  push(r, list, zx_array(r, pair, 2));
  return id;
}

static ZxValue video_read(ZxRuntime *r, Node *node, const char *name) {
  (void)read_media(r, node, "paused");
  if (!strcmp(name, "srcObject")) {
    return field(r, node->media, name);
  }
  if (token_in("videoWidth videoHeight", name)) {
    Canvas *frame = zx_userdata_data(field(r, node->media, "frame"), &canvas_class);
    ZxValue known = field(r, node->media, name);
    if (!frame && known.type == ZX_NUMBER) {
      return known;
    }
    return zx_number(!frame                        ? 0
                     : !strcmp(name, "videoWidth") ? frame->width
                                                   : frame->height);
  }
  ZxValue pair[] = {node->self, zx_utf8(r, name)};
  return zx_native_closure(r, video_operation, pair, 2);
}
