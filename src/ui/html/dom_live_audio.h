/* Contexts that play. They render the graph of dom_offline_audio.h in step with the
 * clock, a little ahead of it, and open the speakers only when something leads there.
 */
enum { LIVE_TICK_MS = 10, LIVE_CATCH_UP_MS = 200 };

/* The frames rendered ahead, for a latency in seconds or by name. */
static double live_audio_frames(ZxRuntime *r, ZxValue hint, double rate) {
  double seconds = 0;
  if (hint.type == ZX_NUMBER) {
    seconds = audio_finite(r, hint);
  } else if (hint.type != ZX_VOID) {
    char name[64];
    member_name(zx_text(r, hint), name);
    if (!token_in("balanced interactive playback", name)) {
      dom_exception(r, "TypeError", "Unknown latency category.");
    }
    if (!strcmp(name, "balanced")) {
      return ceil(rate / 100);
    }
    seconds = strcmp(name, "playback") ? 0 : 1024 / rate;
  }
  return fmin(8192, fmax(512, ceil(seconds * rate)));
}

static AudioFormat live_audio_format(ZxRuntime *r, ZxValue options, double *ahead) {
  AudioFormat spec = {.channels = 2, .frames = 0, .rate = 48000};
  if (options.type != ZX_VOID && options.type != ZX_NULL && !webidl_object(options)) {
    dom_exception(r, "TypeError", "Expected audio options.");
  }
  ZxValue hint = init_field(r, options, "latencyHint", zx_void());
  (void)live_audio_frames(r, hint, spec.rate);
  ZxValue rate = init_field(r, options, "sampleRate", zx_void());
  if (rate.type != ZX_VOID) {
    spec.rate = (float)audio_finite(r, rate);
    if (spec.rate < 3000 || spec.rate > 768000) {
      dom_exception(r, "NotSupportedError", "Sample rate outside [3000, 768000].");
    }
  }
  *ahead = live_audio_frames(r, hint, spec.rate);
  return spec;
}

static void play_quantum(ZxRuntime *r, OfflineContext *ctx) {
  float samples[2 * RENDER_QUANTUM];
  for (int ch = 0; ch < 2; ch++) {
    int kind;
    size_t length;
    const float *plane = zx_numeric_elements(
        ctx->planes.heap->items[ctx->output_width > 1 ? ch : 0], &kind, &length);
    for (size_t i = 0; i < RENDER_QUANTUM; i++) {
      samples[2 * i + ch] = fmaxf(-1, fminf(1, plane[i]));
    }
  }
  /* Without speakers the clock runs on in silence. */
  if (!zx_truth(field(r, ctx->speaker, "missing"))) {
    WaveOutput *out = wave_output(r, ctx->speaker, ctx->rate);
    if (!out || out->write(out->stream, samples, sizeof samples, NULL) < 0) {
      put(r, ctx->speaker, "output", zx_void());
      put(r, ctx->speaker, "missing", zx_boolean(1));
    }
  }
}

static ZxValue live_audio_turn(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)args;
  (void)count;
  OfflineContext *ctx = audio_context_data(r, fn.heap->items[0]);
  if (!zx_same_value(ctx->tick, fn)) {
    return zx_void();
  }
  double now = monotonic_ms();
  double behind = now - ctx->epoch - ctx->frame / ctx->rate * 1000;
  if (behind > LIVE_CATCH_UP_MS) {
    ctx->epoch += behind - LIVE_CATCH_UP_MS;
  }
  double until = (now - ctx->epoch) / 1000 * ctx->rate + ctx->ahead;
  WorkerRealm *w = zx_userdata_data(ctx->realm, &worker_class);
  /* A handler that the graph calls may suspend or close the context. */
  while (ctx->frame + RENDER_QUANTUM <= until && zx_same_value(ctx->tick, fn)) {
    ctx->base = ctx->frame;
    audio_render_graph(r, ctx, RENDER_QUANTUM);
    if (w) {
      put(&w->runtime, w->scope, "currentFrame", zx_number(ctx->frame));
      put(&w->runtime, w->scope, "currentTime", zx_number(ctx->frame / ctx->rate));
    }
    int heard = ctx->inputs.heap->length > 0;
    for (size_t i = 0; w && i < ctx->nodes.heap->length; i++) {
      ZxValue node = ctx->nodes.heap->items[i];
      heard |= zx_truth(node.heap->items[AUDIO_CONNECTED]);
      render_processor(w, node, ctx->planes, 0, RENDER_QUANTUM);
    }
    if (heard) {
      play_quantum(r, ctx);
    }
    ctx->frame += RENDER_QUANTUM;
  }
  if (w) {
    schedule_worker(w, 0);
  }
  if (zx_same_value(ctx->tick, fn)) {
    queue_task(r, fn, zx_array(r, NULL, 0), LIVE_TICK_MS, 0, 0);
  }
  return zx_void();
}

static void run_live_audio(ZxRuntime *r, ZxValue self, OfflineContext *ctx) {
  offline_state(r, self, ctx, AUDIO_RUNNING);
  ctx->epoch = monotonic_ms() - ctx->frame / ctx->rate * 1000;
  ctx->tick = zx_native_closure(r, live_audio_turn, &self, 1);
  queue_task(r, ctx->tick, zx_array(r, NULL, 0), 0, 0, 0);
}

static void start_live_audio(ZxRuntime *r, ZxValue self, OfflineContext *ctx) {
  ctx->planes = audio_channels(r, ctx->channels, RENDER_QUANTUM);
  ctx->speaker = zx_object(r, NULL, NULL, 0);
  run_live_audio(r, self, ctx);
}

enum { LIVE_BASE, LIVE_OUTPUT, LIVE_CLOSE, LIVE_RESUME, LIVE_SUSPEND, LIVE_STAMP };

static const char *const live_names[] = {"baseLatency", "outputLatency", "close",
                                         "resume",      "suspend",       NULL};

static ZxValue live_audio_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)fn;
  (void)count;
  ZxValue self = args[1].heap->items[0];
  OfflineContext *ctx = audio_context_data(r, self);
  if (!ctx || !ctx->live) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  int op = (int)args[0].number;
  double latency =
      zx_userdata_data(field(r, ctx->speaker, "output"), &wave_output_class) ? 0.1 : 0;
  if (op == LIVE_BASE || op == LIVE_OUTPUT) {
    return zx_number(op == LIVE_BASE ? ctx->ahead / ctx->rate : latency);
  }
  if (op == LIVE_STAMP) {
    /* The frame that is being heard now, and the time of the page at which it is. */
    double heard = fmax(0, (ctx->frame - ctx->ahead) / ctx->rate - latency);
    ZxValue out = zx_object(r, NULL, NULL, 0);
    put(r, out, "contextTime", zx_number(heard));
    put(r, out, "performanceTime",
        zx_number(heard ? fmax(0, ctx->epoch + (heard + latency) * 1000 -
                                      host_state(r).heap->items[3].number)
                        : 0));
    return out;
  }
  if (ctx->state == AUDIO_CLOSED) {
    char why[64];
    snprintf(why, sizeof why, "Cannot %s a closed AudioContext.", live_names[op]);
    return audio_invalid_state(r, why);
  }
  if (op == LIVE_RESUME) {
    if (ctx->state != AUDIO_RUNNING) {
      run_live_audio(r, self, ctx);
    }
  } else {
    int next = op == LIVE_CLOSE ? AUDIO_CLOSED : AUDIO_SUSPENDED;
    ctx->tick = zx_void();
    put(r, ctx->speaker, "output", zx_void());
    if (ctx->state != next) {
      offline_state(r, self, ctx, next);
    }
  }
  return zx_promise_resolve(r, zx_promise_new(r), zx_void());
}

/* Gives U, a node that joins the graph to an element or a stream, its sound. */
static void audio_media_unit(ZxRuntime *r, AudioUnit *u, double rate, ZxValue source) {
  u->position = -1;
  if (u->kind == AU_SINK) {
    u->ring = audio_ring(r, rate);
    ZxValue track = make_audio_track(
        r, u->ring, zx_utf8(r, "MediaStreamAudioDestinationNode"), zx_void());
    define_hidden(r, u->self, "stream",
                  capture_stream(r, class_prototype(r, class_fields(r), "MediaStream"),
                                 zx_array(r, &track, 1)),
                  0);
    return;
  }
  if (u->kind == AU_ELEMENT) {
    Node *node = zx_userdata_data(source, &node_class);
    if (!node || !element_in(node, "audio video")) {
      dom_exception(r, "TypeError", "Expected a media element.");
    }
    (void)read_media(r, node, "paused");
    if (field(r, node->media, "audioNode").type != ZX_VOID) {
      dom_exception(r, "InvalidStateError", "The element already feeds an audio node.");
    }
    u->ring = audio_ring(r, 48000);
    put(r, node->media, "audioNode", u->ring);
    put(r, node->media, "output", zx_void());
    define_hidden(r, u->self, "mediaElement", source, 0);
    return;
  }
  ZxValue tracks = field(r, media_private(r, source, HOST_MEDIA_STREAM_KEY), "tracks");
  char least[64] = "";
  for (size_t i = 0; i < tracks.heap->length; i++) {
    ZxValue data = track_data(r, tracks.heap->items[i]);
    char id[64];
    member_name(field(r, data, "id"), id);
    if (field(r, data, "source").type != ZX_VOID &&
        (!*least || strcmp(id, least) < 0)) {
      strcpy(least, id);
      u->track = data;
      u->ring = field(r, data, "source");
    }
  }
  if (!*least) {
    dom_exception(r, "InvalidStateError", "The stream has no audio track.");
  }
  define_hidden(r, u->self, "mediaStream", source, 0);
}

/* CAPTURED is what a context needs to construct itself. A fifth value tells the
 * constructor that this one plays. */
static void live_audio_globals(ZxRuntime *r, ZxValue fields, const ZxValue *captured,
                               ZxValue base) {
  ZxValue values[5];
  memcpy(values, captured, 4 * sizeof *values);
  values[4] = zx_boolean(1);
  ZxValue ctor = zx_native_closure(r, offline_context, values, 5);
  put(r, fields, "AudioContext", ctor);
  give_prototype(r, ctor, zx_utf8(r, "AudioContext"));
  define_with(r, ctor, zx_utf8(r, "length"), property_of(r, zx_number(0), 0, 0));
  ZxValue proto = field(r, ctor, "prototype");
  link_parent(r, proto, base);
  for (int i = LIVE_BASE; i <= LIVE_SUSPEND; i++) {
    if (i <= LIVE_OUTPUT) {
      webidl_getter(r, proto, live_names[i], live_audio_member, i);
    } else {
      put(r, proto, live_names[i],
          receiver_function(r, live_audio_member, zx_number(i), live_names[i], 0));
    }
  }
  put(r, proto, "getOutputTimestamp",
      receiver_function(r, live_audio_member, zx_number(LIVE_STAMP),
                        "getOutputTimestamp", 0));
  for (int k = AU_ELEMENT; k <= AU_SINK; k++) {
    put(r, proto, audio_types[k].factory,
        receiver_function(r, audio_factory, zx_number(k), audio_types[k].factory,
                          k != AU_SINK));
  }
}
