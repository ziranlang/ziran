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

static ZxValue audio_construct_unit(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue construct_offline_context(ZxRuntime *r, ZxValue fn, ZxValue list) {
  /* Audio node constructors capture a kind. The context captures its realm prototypes.
   */
  if (fn.heap->items[0].type == ZX_NUMBER) {
    return audio_construct_unit(r, fn, list.heap->items, list.heap->length);
  }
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
  ctx->graph = zx_array(r, NULL, 0);
  ctx->prototypes = fn.heap->items[2];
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

/* Built-in nodes share the worklet clock, but their graph and automation
 * live in the owning realm. Keep DSP state separate from EventTarget keys. */
enum {
  AU_ANALYSER,
  AU_BIQUAD,
  AU_BUFFER,
  AU_MERGE,
  AU_SPLIT,
  AU_CONSTANT,
  AU_CONVOLVER,
  AU_DELAY,
  AU_COMPRESSOR,
  AU_GAIN,
  AU_IIR,
  AU_OSC,
  AU_PANNER,
  AU_SCRIPT,
  AU_STEREO,
  AU_SHAPER,
  AU_WAVE,
  AU_LISTENER,
  AU_PARAM
};

static const struct {
  const char *name, *factory;
} audio_types[] = {{"AnalyserNode", "createAnalyser"},
                   {"BiquadFilterNode", "createBiquadFilter"},
                   {"AudioBufferSourceNode", "createBufferSource"},
                   {"ChannelMergerNode", "createChannelMerger"},
                   {"ChannelSplitterNode", "createChannelSplitter"},
                   {"ConstantSourceNode", "createConstantSource"},
                   {"ConvolverNode", "createConvolver"},
                   {"DelayNode", "createDelay"},
                   {"DynamicsCompressorNode", "createDynamicsCompressor"},
                   {"GainNode", "createGain"},
                   {"IIRFilterNode", "createIIRFilter"},
                   {"OscillatorNode", "createOscillator"},
                   {"PannerNode", "createPanner"},
                   {"ScriptProcessorNode", "createScriptProcessor"},
                   {"StereoPannerNode", "createStereoPanner"},
                   {"WaveShaperNode", "createWaveShaper"},
                   {"PeriodicWave", "createPeriodicWave"},
                   {"AudioListener", NULL},
                   {"AudioParam", NULL}};
typedef struct AudioUnit AudioUnit;

struct AudioUnit {
  int kind, inputs, outputs, started, ended, assigned, fixed, krate, fft;
  double value, min, max, start, stop, offset, duration, phase, scale;
  ZxValue self, context, links, events, buffer, curve, wave, real, imag, type;
  AudioUnit *params[9];
};

static void audio_trace_unit(void *data, void (*mark)(ZxValue)) {
  AudioUnit *u = data;
  mark(u->self);
  mark(u->context);
  mark(u->links);
  mark(u->events);
  mark(u->buffer);
  mark(u->wave);
  mark(u->curve);
  mark(u->real);
  mark(u->imag);
  mark(u->type);
}

static const ZxClass audio_unit_class = {"Audio graph unit", free, audio_trace_unit};

static AudioUnit *audio_unit(ZxRuntime *r, ZxValue object) {
  ZxValue state = hidden_state(r, object);
  if (state.type != ZX_OBJECT) {
    return NULL;
  }
  ZxValue keys[] = {state, host_state(r).heap->items[HOST_AUDIO_CONTEXT_KEY]};
  return zx_userdata_data(zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2),
                          &audio_unit_class);
}

static AudioUnit *audio_new_unit(ZxRuntime *r, OfflineContext *ctx, ZxValue context,
                                 int kind) {
  AudioUnit *u = calloc(1, sizeof *u);
  if (!u) {
    zx_error("out of memory");
  }
  u->kind = kind;
  u->context = context;
  u->stop = u->duration = INFINITY;
  u->curve = u->buffer = zx_null();
  u->scale = 1;
  ZxValue handle = zx_userdata(r, &audio_unit_class, u, zx_void());
  push(r, ctx->graph, handle);
  ZxValue registry = own_fields(r);
  ZxRoots roots = {r->roots, &registry, 1};
  r->roots = &roots;
  ZxValue slots[] = {registry, host_state(r).heap->items[HOST_AUDIO_CONTEXT_KEY],
                     zx_utf8(r, "Object"), handle};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), slots, 4);
  const char *name = audio_types[kind].name;
  u->self = with_state(r, name, registry, ctx->prototypes.heap->items[kind]);
  u->links = zx_array(r, NULL, 0);
  u->events = zx_array(r, NULL, 0);
  r->roots = roots.parent;
  return u;
}

static double audio_finite(ZxRuntime *r, ZxValue v) {
  double x = webidl_number(r, v).number;
  if (!isfinite(x) || fabs(x) > FLT_MAX) {
    dom_exception(r, "TypeError", "Expected a finite audio value");
  }
  return x;
}

static ZxValue audio_floats(ZxRuntime *r, ZxValue data) {
  int kind = 0;
  size_t n = 0;
  zx_numeric_elements(data, &kind, &n);
  if (data.type != ZX_ARRAY && kind != ZX_TA_F32 && kind != ZX_TA_F64) {
    dom_exception(r, "TypeError", "Expected a numeric sequence");
  }
  ZxValue args[] = {zx_number(ZX_TA_F32), zx_number(ZX_TA_NEW), data};
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY), args, 3);
}

static size_t audio_length(ZxValue a) {
  int kind = 0;
  size_t n = 0;
  zx_numeric_elements(a, &kind, &n);
  return n;
}

static void audio_parameter(ZxRuntime *r, OfflineContext *ctx, AudioUnit *u, int index,
                            ZxValue opts, const char *key, double initial, double min,
                            double max) {
  AudioUnit *p = audio_new_unit(r, ctx, u->context, AU_PARAM);
  u->params[index] = p;
  p->min = min;
  p->max = max;
  p->fixed = p->krate = u->kind == AU_COMPRESSOR || u->kind == AU_BUFFER;
  p->value = (float)fmax(
      min, fmin(max, audio_finite(r, init_field(r, opts, key, zx_number(initial)))));
  define_hidden(r, p->self, "defaultValue", zx_number((float)initial), 0);
  define_hidden(r, p->self, "minValue", zx_number((float)min), 0);
  define_hidden(r, p->self, "maxValue", zx_number((float)max), 0);
  define_hidden(r, u->self, key, p->self, 0);
}

enum { AP_VALUE = 1, AP_RATE, AP_BUFFER, AP_CURVE, AP_TYPE, AP_FFT, AP_BINS };

static ZxValue audio_property(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  int slot = args[0].number, set = slot < 0;
  ZxValue *call = args[1].heap->items;
  AudioUnit *u = audio_unit(r, call[0]);
  if (!u) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  ZxValue v = args[1].heap->length > 1 ? call[1] : zx_void();
  switch (abs(slot)) {
  case AP_VALUE:
    if (set) {
      u->value = (float)fmin(u->max, fmax(u->min, audio_finite(r, v)));
    }
    return zx_number(u->value);
  case AP_RATE:
    if (set) {
      int k = zx_same_value(zx_text(r, v), zx_utf8(r, "k-rate"));
      if (u->fixed && !k) {
        dom_exception(r, "InvalidStateError", "Fixed automation rate");
      }
      u->krate = k;
    }
    return zx_utf8(r, u->krate ? "k-rate" : "a-rate");
  case AP_BUFFER:
    if (set) {
      if (v.type != ZX_NULL) {
        if (audio_buffer_data(r, v).type != ZX_ARRAY) {
          dom_exception(r, "TypeError", "Expected AudioBuffer");
        }
        if (u->kind == AU_BUFFER && u->assigned) {
          dom_exception(r, "InvalidStateError", "Buffer already assigned");
        }
        u->assigned = 1;
      }
      u->buffer = v;
    }
    return u->buffer;
  case AP_CURVE:
    if (set) {
      if (v.type != ZX_NULL) {
        v = audio_floats(r, v);
        if (audio_length(v) < 2) {
          dom_exception(r, "InvalidAccessError", "Curve requires at least two values");
        }
      }
      u->curve = v;
    }
    return u->curve;
  case AP_TYPE:
    if (set) {
      char name[64];
      v = zx_text(r, v);
      member_name(v, name);
      if (!strcmp(name, "custom")) {
        dom_exception(r, "InvalidStateError", "Use setPeriodicWave");
      }
      if (token_in("sine square sawtooth triangle", name)) {
        u->type = v;
        u->wave = zx_void();
      }
    }
    return u->type;
  case AP_FFT:
    if (set) {
      unsigned n = webidl_uint32(r, v);
      if (n < 32 || n > 32768 || (n & (n - 1))) {
        dom_exception(r, "IndexSizeError", "Invalid FFT size");
      }
      u->fft = n;
    }
    return zx_number(u->fft);
  default:
    return zx_number(u->fft / 2);
  }
}

static void audio_accessor(ZxRuntime *r, ZxValue proto, const char *name, int slot) {
  ZxValue desc = zx_object(r, NULL, NULL, 0);
  ZxRoots roots = {r->roots, &desc, 1};
  r->roots = &roots;
  put(r, desc, "get", receiver_function(r, audio_property, zx_number(slot), name, 0));
  if (slot != AP_BINS) {
    put(r, desc, "set",
        receiver_function(r, audio_property, zx_number(-slot), name, 1));
  }
  put(r, desc, "enumerable", zx_boolean(1));
  put(r, desc, "configurable", zx_boolean(1));
  define_with(r, proto, zx_utf8(r, name), desc);
  r->roots = roots.parent;
}

static void audio_wave_set(ZxRuntime *r, AudioUnit *u, ZxValue wave) {
  AudioUnit *w = audio_unit(r, wave);
  if (!w || w->kind != AU_WAVE) {
    dom_exception(r, "TypeError", "Expected a periodic wave");
  }
  u->wave = wave;
  u->type = zx_utf8(r, "custom");
}

static int audio_scheduled(int k) {
  return k == AU_BUFFER || k == AU_CONSTANT || k == AU_OSC;
}

static ZxValue audio_make_unit(ZxRuntime *r, ZxValue context, int k,
                               const ZxValue *args, size_t n, int factory) {
  OfflineContext *ctx = audio_context_data(r, context);
  if (!ctx) {
    dom_exception(r, "TypeError", "Expected an audio context");
  }
  ZxValue opts = !factory && n ? args[0] : zx_void();
  AudioUnit *u = audio_new_unit(r, ctx, context, k);
  ZxValue node = u->self;
#define OPT(key, initial) init_field(r, opts, key, initial)
#define PARAM(i, key, x, min, max) audio_parameter(r, ctx, u, i, opts, key, x, min, max)
#define NUM(key, x) put(r, node, key, OPT(key, zx_number(x)))
#define STR(key, x) put(r, node, key, OPT(key, zx_utf8(r, x)))
  if (k < AU_WAVE) {
    u->inputs = !audio_scheduled(k);
    u->outputs = 1;
    if (k == AU_MERGE || k == AU_SPLIT) {
      unsigned ports = webidl_uint32(
          r, factory && n ? args[0]
                          : OPT(k == AU_MERGE ? "numberOfInputs" : "numberOfOutputs",
                                zx_number(6)));
      if (!ports || ports > 32) {
        dom_exception(r, "IndexSizeError", "Invalid channel count");
      }
      if (k == AU_MERGE) {
        u->inputs = ports;
      } else {
        u->outputs = ports;
      }
    }
    define_hidden(r, node, "context", context, 0);
    define_hidden(r, node, "numberOfInputs", zx_number(u->inputs), 0);
    define_hidden(r, node, "numberOfOutputs", zx_number(u->outputs), 0);
    NUM("channelCount", 2);
    STR("channelCountMode", "max");
    STR("channelInterpretation", "speakers");
    if (audio_scheduled(k)) {
      put(r, node, "onended", zx_null());
    }
  }
  switch (k) {
  case AU_GAIN:
    PARAM(0, "gain", 1, -FLT_MAX, FLT_MAX);
    break;
  case AU_STEREO:
    PARAM(0, "pan", 0, -1, 1);
    break;
  case AU_CONSTANT:
    PARAM(0, "offset", 1, -FLT_MAX, FLT_MAX);
    break;
  case AU_OSC: {
    PARAM(0, "frequency", 440, -ctx->rate / 2, ctx->rate / 2);
    PARAM(1, "detune", 0, -153600, 153600);
    u->type = OPT("type", zx_utf8(r, "sine"));
    ZxValue wave = OPT("periodicWave", zx_void());
    if (wave.type != ZX_VOID) {
      audio_wave_set(r, u, wave);
    } else if (zx_same_value(u->type, zx_utf8(r, "custom"))) {
      dom_exception(r, "InvalidStateError", "Missing periodic wave");
    }
    break;
  }
  case AU_BUFFER:
    PARAM(0, "playbackRate", 1, -FLT_MAX, FLT_MAX);
    PARAM(1, "detune", 0, -153600, 153600);
    put(r, node, "loop", OPT("loop", zx_boolean(0)));
    NUM("loopStart", 0);
    NUM("loopEnd", 0);
    put(r, node, "buffer", OPT("buffer", zx_null()));
    break;
  case AU_SHAPER:
    STR("oversample", "none");
    put(r, node, "curve", OPT("curve", zx_null()));
    break;
  case AU_SCRIPT: {
    unsigned size = n ? webidl_uint32(r, args[0]) : 0;
    if (!size) {
      size = 256;
    }
    if (size < 256 || size > 16384 || (size & (size - 1))) {
      dom_exception(r, "IndexSizeError", "Invalid processor buffer size");
    }
    define_hidden(r, node, "bufferSize", zx_number(size), 0);
    put(r, node, "onaudioprocess", zx_null());
    break;
  }
  case AU_DELAY: {
    double max =
        audio_finite(r, factory && n ? args[0] : OPT("maxDelayTime", zx_number(1)));
    if (max <= 0 || max >= 180) {
      dom_exception(r, "NotSupportedError", "Invalid delay");
    }
    PARAM(0, "delayTime", 0, 0, max);
    break;
  }
  case AU_CONVOLVER:
    put(r, node, "normalize",
        zx_boolean(!zx_truth(OPT("disableNormalization", zx_boolean(0)))));
    put(r, node, "buffer", OPT("buffer", zx_null()));
    break;
  case AU_COMPRESSOR:
    PARAM(0, "attack", 0.003, 0, 1);
    PARAM(1, "knee", 30, 0, 40);
    PARAM(2, "ratio", 12, 1, 20);
    PARAM(3, "release", 0.25, 0, 1);
    PARAM(4, "threshold", -24, -100, 0);
    define_hidden(r, node, "reduction", zx_number(0), 0);
    break;
  case AU_BIQUAD:
    PARAM(0, "frequency", 350, 0, ctx->rate / 2);
    PARAM(1, "detune", 0, -153600, 153600);
    PARAM(2, "gain", 0, -FLT_MAX, 1541);
    PARAM(3, "Q", 1, -FLT_MAX, FLT_MAX);
    STR("type", "lowpass");
    break;
  case AU_ANALYSER:
    NUM("fftSize", 2048);
    NUM("minDecibels", -100);
    NUM("maxDecibels", -30);
    NUM("smoothingTimeConstant", 0.8);
    break;
  case AU_PANNER:
  case AU_LISTENER: {
    const char *prefix[] = {"position", k == AU_PANNER ? "orientation" : "forward",
                            "up"};
    for (int j = 0; j < (k == AU_PANNER ? 6 : 9); j++) {
      char key[32];
      snprintf(key, sizeof key, "%s%c", prefix[j / 3], 'X' + j % 3);
      PARAM(j, key, k == AU_PANNER ? j == 3 : j == 5 ? -1 : j == 7, -FLT_MAX, FLT_MAX);
    }
    if (k == AU_PANNER) {
      NUM("coneInnerAngle", 360);
      NUM("coneOuterAngle", 360);
      NUM("coneOuterGain", 0);
      NUM("maxDistance", 10000);
      NUM("refDistance", 1);
      NUM("rolloffFactor", 1);
      STR("distanceModel", "inverse");
      STR("panningModel", "equalpower");
    }
    break;
  }
  case AU_IIR:
  case AU_WAVE: {
    int wave = k == AU_WAVE;
    ZxValue real =
        factory && n ? args[0] : OPT(wave ? "real" : "feedforward", zx_void());
    if (real.type != ZX_VOID) {
      u->real = audio_floats(r, real);
    }
    ZxValue imag =
        factory && n > 1 ? args[1] : OPT(wave ? "imag" : "feedback", zx_void());
    if (imag.type != ZX_VOID) {
      u->imag = audio_floats(r, imag);
    }
    size_t a = audio_length(u->real), b = audio_length(u->imag);
    if (wave) {
      if ((a && b && a != b) || (a && a < 2) || (b && b < 2)) {
        dom_exception(r, "IndexSizeError", "Invalid Fourier coefficient lengths");
      }
      if (factory && n > 2) {
        opts = args[2];
      }
      u->scale = zx_truth(OPT("disableNormalization", zx_boolean(0))) ? 1 : 0;
    } else if (!a || a > 20 || !b || b > 20 ||
               !zx_get(r, u->imag, zx_number(0)).number) {
      dom_exception(r, "NotSupportedError", "Invalid IIR coefficients");
    }
    break;
  }
  }
#undef PARAM
#undef OPT
#undef NUM
#undef STR
  return node;
}

static ZxValue audio_construct_unit(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  if (!count) {
    dom_exception(r, "TypeError", "Missing audio context");
  }
  return audio_make_unit(r, args[0], fn.heap->items[0].number, args + 1, count - 1, 0);
}

static ZxValue audio_factory(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  ZxValue list = args[1];
  return audio_make_unit(r, list.heap->items[0], args[0].number, list.heap->items + 1,
                         list.heap->length - 1, 1);
}

static ZxValue audio_listener(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  ZxValue context = args[1].heap->items[0];
  OfflineContext *ctx = audio_context_data(r, context);
  if (!ctx) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  if (ctx->listener.type == ZX_VOID) {
    ctx->listener = audio_make_unit(r, context, AU_LISTENER, NULL, 0, 0);
  }
  return ctx->listener;
}

static ZxValue audio_interfaces(ZxRuntime *r, ZxValue fields, ZxValue base,
                                ZxValue node) {
  ZxValue scheduled = audio_interface(r, fields, "AudioScheduledSourceNode");
  link_parent(r, scheduled, node);
  ZxValue protos = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &protos, 1};
  r->roots = &roots;
  for (int k = 0; k <= AU_PARAM; k++) {
    const char *name = audio_types[k].name, *method = audio_types[k].factory;
    ZxValue id = zx_number(k);
    ZxValue ctor = zx_native_closure(
        r, k == AU_SCRIPT || k >= AU_LISTENER ? illegal_constructor : offline_context,
        &id, 1);
    put(r, fields, name, ctor);
    give_prototype(r, ctor, zx_utf8(r, name));
    ZxValue proto = field(r, ctor, "prototype");
    push(r, protos, proto);
    if (k < AU_WAVE) {
      link_parent(r, proto, audio_scheduled(k) ? scheduled : node);
    }
    if (method) {
      put(r, base, method,
          receiver_function(r, audio_factory, id, method,
                            k == AU_IIR || k == AU_WAVE ? 2 : 0));
    }
    if (k == AU_PARAM) {
      audio_accessor(r, proto, "value", AP_VALUE);
      audio_accessor(r, proto, "automationRate", AP_RATE);
    }
    if (k == AU_BUFFER || k == AU_CONVOLVER) {
      audio_accessor(r, proto, "buffer", AP_BUFFER);
    }
    if (k == AU_OSC) {
      audio_accessor(r, proto, "type", AP_TYPE);
    }
    if (k == AU_SHAPER) {
      audio_accessor(r, proto, "curve", AP_CURVE);
    }
    if (k == AU_ANALYSER) {
      audio_accessor(r, proto, "fftSize", AP_FFT);
      audio_accessor(r, proto, "frequencyBinCount", AP_BINS);
    }
  }
  webidl_getter(r, base, "listener", audio_listener, 0);
  r->roots = roots.parent;
  return protos;
}

static void audio_globals(ZxRuntime *r, ZxValue fields) {
  ZxValue buffer = audio_buffer_interface(r, fields);
  ZxValue base = audio_interface(r, fields, "BaseAudioContext");
  ZxValue node = audio_interface(r, fields, "AudioNode");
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
  ZxValue captured[] = {buffer, output, audio_interfaces(r, fields, base, node)};
  ZxValue ctor = zx_native_closure(r, offline_context, captured, 3);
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
