/* Pause requests address render quanta. The destination contains only the
 * requested samples even when the clock ends on a later block boundary. */
static void offline_state(ZxRuntime *r, ZxValue target, OfflineContext *ctx,
                          int state) {
  ctx->state = state;
  queue_event(r, target, new_event(r, "Event", "statechange"));
}

static ZxValue render_offline(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)args;
  (void)count;
  ZxValue target = fn.heap->items[0];
  OfflineContext *ctx = audio_context_data(r, target);
  WorkerRealm *w = zx_userdata_data(ctx->realm, &worker_class);
  while (ctx->frame < ctx->length) {
    ZxHeap *pending = ctx->pauses.heap;
    if (pending->length && pending->items[0].number == ctx->frame) {
      ZxValue pause = pending->items[1];
      offline_state(r, target, ctx, AUDIO_SUSPENDED);
      remove_index(ctx->pauses, 0);
      remove_index(ctx->pauses, 0);
      zx_promise_resolve(r, pause, zx_void());
      return zx_void();
    }
    if (!w) {
      /* Without processors the zero-filled planes already hold silence. */
      ctx->frame = pending->length ? (uint64_t)pending->items[0].number
                                   : ((uint64_t)ctx->length + RENDER_QUANTUM - 1) /
                                         RENDER_QUANTUM * RENDER_QUANTUM;
      continue;
    }
    size_t frames = ctx->length - ctx->frame;
    if (frames > RENDER_QUANTUM) {
      frames = RENDER_QUANTUM;
    }
    put(&w->runtime, w->scope, "currentFrame", zx_number(ctx->frame));
    put(&w->runtime, w->scope, "currentTime", zx_number(ctx->frame / ctx->rate));
    for (size_t i = 0; i < ctx->nodes.heap->length; i++) {
      render_processor(w, ctx->nodes.heap->items[i], ctx->planes, (size_t)ctx->frame,
                       frames);
    }
    ctx->frame += RENDER_QUANTUM;
  }
  if (w) {
    schedule_worker(w, 0);
  }
  AudioFormat spec = {ctx->channels, ctx->length, ctx->rate};
  ZxValue buffer = audio_buffer(r, ctx->buffer_proto, spec, ctx->planes);
  ZxRoots roots = {r->roots, &buffer, 1};
  r->roots = &roots;
  ctx->planes = zx_void();
  ctx->pauses = zx_array(r, NULL, 0);
  offline_state(r, target, ctx, AUDIO_CLOSED);
  ZxValue event = new_event(r, "OfflineAudioCompletionEvent", "complete");
  set_part(r, event, "renderedBuffer", buffer);
  dispatch_event(r, target, event);
  zx_promise_resolve(r, ctx->rendering, buffer);
  ctx->rendering = zx_void();
  r->roots = roots.parent;
  return zx_void();
}

static void run_offline(ZxRuntime *r, ZxValue target, OfflineContext *ctx) {
  offline_state(r, target, ctx, AUDIO_RUNNING);
  queue_task(r, zx_native_closure(r, render_offline, &target, 1), zx_array(r, NULL, 0),
             0, 0, 0);
}

enum {
  CTX_LENGTH,
  CTX_RATE,
  CTX_TIME,
  CTX_STATE,
  CTX_DESTINATION,
  CTX_WORKLET,
  CTX_CREATE,
  CTX_START,
  CTX_RESUME,
  CTX_SUSPEND
};

static const char *const context_names[] = {
    "length",       "sampleRate",   "currentTime",    "state",  "destination",
    "audioWorklet", "createBuffer", "startRendering", "resume", "suspend"};

static ZxValue audio_invalid_state(ZxRuntime *r, const char *why) {
  return zx_promise_reject(r, zx_promise_new(r),
                           dom_error(r, "InvalidStateError", why));
}

static ZxValue offline_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  ZxValue *call = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  OfflineContext *ctx = audio_context_data(r, call[0]);
  if (!ctx) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  switch ((int)args[0].number) {
  case CTX_LENGTH:
    return zx_number(ctx->length);
  case CTX_RATE:
    return zx_number(ctx->rate);
  case CTX_TIME:
    return zx_number(ctx->frame / ctx->rate);
  case CTX_STATE:
    return zx_utf8(r, ctx->state == AUDIO_RUNNING  ? "running"
                      : ctx->state == AUDIO_CLOSED ? "closed"
                                                   : "suspended");
  case CTX_DESTINATION:
    return ctx->destination;
  case CTX_WORKLET:
    return ctx->worklet;
  case CTX_CREATE: {
    AudioFormat spec = audio_format(r, call + 1, n, 0);
    return audio_buffer(r, ctx->buffer_proto, spec,
                        audio_channels(r, spec.channels, spec.frames));
  }
  case CTX_START:
    if (ctx->state == AUDIO_CLOSED || ctx->rendering.type != ZX_VOID) {
      return audio_invalid_state(r, "Rendering already started.");
    }
    ctx->planes = audio_channels(r, ctx->channels, ctx->length);
    ctx->rendering = zx_promise_new(r);
    run_offline(r, call[0], ctx);
    return ctx->rendering;
  case CTX_RESUME:
    if (ctx->state == AUDIO_CLOSED || ctx->rendering.type == ZX_VOID) {
      return audio_invalid_state(r, "No rendering in progress.");
    }
    if (ctx->state == AUDIO_SUSPENDED) {
      run_offline(r, call[0], ctx);
    }
    return zx_promise_resolve(r, zx_promise_new(r), zx_void());
  }
  need_arguments(r, "OfflineAudioContext", "suspend", n, 1);
  double time = webidl_number(r, call[1]).number;
  if (!isfinite(time)) {
    return zx_promise_reject(r, zx_promise_new(r),
                             dom_error(r, "TypeError", "Expected a finite time."));
  }
  double at = ceil(floor(time * ctx->rate) / RENDER_QUANTUM) * RENDER_QUANTUM;
  if (ctx->state == AUDIO_CLOSED || time < 0 || time >= ctx->length / ctx->rate ||
      at < ctx->frame) {
    return audio_invalid_state(r, "Time outside the remaining render.");
  }
  ZxValue list = ctx->pauses;
  size_t i = 0;
  while (i < list.heap->length && list.heap->items[i].number < at) {
    i += 2;
  }
  if (i < list.heap->length && list.heap->items[i].number == at) {
    return audio_invalid_state(r, "Pause already scheduled in this quantum.");
  }
  ZxValue promise = zx_promise_new(r);
  push(r, list, zx_void());
  push(r, list, zx_void());
  memmove(list.heap->items + i + 2, list.heap->items + i,
          (list.heap->length - i - 2) * sizeof(ZxValue));
  list.heap->items[i] = zx_number(at);
  list.heap->items[i + 1] = promise;
  return promise;
}

/* Web IDL promise-returning operations reject on conversion errors too. */
static ZxValue offline_promise(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  ZxValue outcome;
  if (!zx_protected_call(r, zx_native_closure(r, offline_member, NULL, 0), args, count,
                         &outcome)) {
    return zx_promise_reject(r, zx_promise_new(r), outcome);
  }
  return outcome;
}

static ZxValue offline_context(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "Please use the 'new' operator.");
}

static ZxValue construct_offline_context(ZxRuntime *r, ZxValue fn, ZxValue list) {
  const ZxValue *args = list.heap->items;
  size_t count = list.heap->length;
  AudioFormat spec = audio_format(r, args, count, count == 1);
  OfflineContext *ctx = calloc(1, sizeof *ctx);
  if (!ctx) {
    zx_error("out of memory");
  }
  ctx->channels = spec.channels;
  ctx->length = spec.frames;
  ctx->rate = spec.rate;
  ctx->buffer_proto = fn.heap->items[0];
  ZxValue live[] = {zx_userdata(r, &audio_class, ctx, zx_void()), zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  ctx->modules = zx_object(r, NULL, NULL, 0);
  ctx->nodes = zx_array(r, NULL, 0);
  ctx->pauses = zx_array(r, NULL, 0);
  live[1] = own_fields(r);
  ZxValue slots[] = {live[1], host_state(r).heap->items[HOST_AUDIO_CONTEXT_KEY],
                     zx_utf8(r, "Object"), live[0]};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), slots, 4);
  live[2] = with_state(r, "OfflineAudioContext", live[1], field(r, fn, "prototype"));
  ctx->worklet = zx_object(r, NULL, NULL, 0);
  put(r, ctx->worklet, "addModule",
      zx_native_closure(r, audio_add_module, &live[0], 1));
  ctx->destination =
      with_state(r, "AudioDestinationNode", own_fields(r), fn.heap->items[1]);
  ctx->output_width = ctx->channels;
  put(r, ctx->destination, "channelCountMode", zx_utf8(r, "explicit"));
  put(r, ctx->destination, "channelInterpretation", zx_utf8(r, "speakers"));
  put(r, ctx->destination, "numberOfInputs", zx_number(1));
  put(r, ctx->destination, "numberOfOutputs", zx_number(0));
  define_hidden(r, ctx->destination, "context", live[2], 0);
  put(r, live[2], "oncomplete", zx_null());
  put(r, live[2], "onstatechange", zx_null());
  r->roots = roots.parent;
  return live[2];
}

static ZxValue audio_destination_width(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                       size_t count) {
  (void)fn;
  (void)count;
  ZxValue receiver = args[1].heap->items[0];
  if (hidden_state(r, receiver).type != ZX_OBJECT) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  OfflineContext *ctx = audio_context_data(r, field(r, receiver, "context"));
  if (!ctx || ctx->destination.heap != receiver.heap) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  if (zx_truth(args[0])) {
    uint32_t width =
        webidl_uint32(r, args[1].heap->length > 1 ? args[1].heap->items[1] : zx_void());
    if (!width || width > 32) {
      dom_exception(r, "NotSupportedError", "Invalid destination channel count.");
    }
    ctx->output_width = width;
    return zx_void();
  }
  return zx_number(ctx->output_width);
}

static ZxValue audio_interface(ZxRuntime *r, ZxValue fields, const char *name) {
  ZxValue type = zx_native_closure(r, illegal_constructor, NULL, 0);
  put(r, fields, name, type);
  give_prototype(r, type, zx_utf8(r, name));
  return field(r, type, "prototype");
}

static void audio_globals(ZxRuntime *r, ZxValue fields) {
  ZxValue buffer = audio_buffer_interface(r, fields);
  ZxValue base = audio_interface(r, fields, "BaseAudioContext");
  audio_interface(r, fields, "AudioNode");
  ZxValue output = audio_interface(r, fields, "AudioDestinationNode");
  webidl_getter(r, output, "maxChannelCount", audio_destination_width, 0);
  ZxValue desc = zx_object(r, NULL, NULL, 0);
  put(r, desc, "get",
      receiver_function(r, audio_destination_width, zx_boolean(0), "get channelCount",
                        0));
  put(r, desc, "set",
      receiver_function(r, audio_destination_width, zx_boolean(1), "set channelCount",
                        1));
  put(r, desc, "enumerable", zx_boolean(1));
  put(r, desc, "configurable", zx_boolean(1));
  define_with(r, output, zx_utf8(r, "channelCount"), desc);
  ZxValue captured[] = {buffer, output};
  ZxValue ctor = zx_native_closure(r, offline_context, captured, 2);
  put(r, fields, "OfflineAudioContext", ctor);
  give_prototype(r, ctor, zx_utf8(r, "OfflineAudioContext"));
  define_with(r, ctor, zx_utf8(r, "length"), property_of(r, zx_number(1), 0, 0));
  ZxValue offline = field(r, ctor, "prototype");
  for (int i = CTX_LENGTH; i < CTX_CREATE; i++) {
    webidl_getter(r, i == CTX_LENGTH ? offline : base, context_names[i], offline_member,
                  i);
  }
  for (int i = CTX_CREATE; i <= CTX_SUSPEND; i++) {
    put(r, i == CTX_CREATE ? base : offline, context_names[i],
        receiver_function(r, i == CTX_CREATE ? offline_member : offline_promise,
                          zx_number(i), context_names[i],
                          i == CTX_CREATE    ? 3
                          : i == CTX_SUSPEND ? 1
                                             : 0));
  }
  put(r, fields, "AudioWorkletNode", zx_native_closure(r, audio_node, NULL, 0));
}
