/* Pause requests address render quanta. The destination contains only the
 * requested samples even when the clock ends on a later block boundary. */
static void offline_state(ZxRuntime *r, ZxValue target, OfflineContext *ctx,
                          int state) {
  ctx->state = state;
  queue_event(r, target, new_event(r, "Event", "statechange"));
}

static void audio_render_graph(ZxRuntime *, OfflineContext *, size_t);
static AudioFormat live_audio_format(ZxRuntime *, ZxValue, double *);
static void start_live_audio(ZxRuntime *, ZxValue, OfflineContext *);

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
    if (!w && !ctx->graph.heap->length) {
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
    if (w) {
      put(&w->runtime, w->scope, "currentFrame", zx_number(ctx->frame));
      put(&w->runtime, w->scope, "currentTime", zx_number(ctx->frame / ctx->rate));
    }
    if (ctx->graph.heap->length) {
      audio_render_graph(r, ctx, frames);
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
  int playing = fn.heap->length > 4;
  double ahead = 0;
  AudioFormat spec = playing ? live_audio_format(r, count ? args[0] : zx_void(), &ahead)
                             : audio_format(r, args, count, count == 1);
  OfflineContext *ctx = calloc(1, sizeof *ctx);
  if (!ctx) {
    zx_error("out of memory");
  }
  ctx->channels = spec.channels;
  ctx->length = spec.frames;
  ctx->rate = spec.rate;
  ctx->buffer_proto = fn.heap->items[0];
  ctx->live = playing;
  ctx->ahead = ahead;
  ZxValue live[] = {zx_userdata(r, &audio_class, ctx, zx_void()), zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  ctx->inputs = zx_array(r, NULL, 0);
  ctx->graph = zx_array(r, NULL, 0);
  ctx->prototypes = fn.heap->items[2];
  ctx->modules = zx_object(r, NULL, NULL, 0);
  ctx->pauses = zx_array(r, NULL, 0);
  live[1] = own_fields(r);
  ZxValue slots[] = {live[1], host_state(r).heap->items[HOST_AUDIO_CONTEXT_KEY],
                     zx_utf8(r, "Object"), live[0]};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), slots, 4);
  live[2] = with_state(r, playing ? "AudioContext" : "OfflineAudioContext", live[1],
                       field(r, fn, "prototype"));
  ctx->worklet = zx_object(r, NULL, NULL, 0);
  link_parent(r, ctx->worklet, fn.heap->items[3]);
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
  if (playing) {
    start_live_audio(r, live[2], ctx);
  } else {
    put(r, live[2], "oncomplete", zx_null());
  }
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
  AU_ELEMENT,
  AU_STREAM,
  AU_SINK,
  AU_WORKLET,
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
                   {"MediaElementAudioSourceNode", "createMediaElementSource"},
                   {"MediaStreamAudioSourceNode", "createMediaStreamSource"},
                   {"MediaStreamAudioDestinationNode", "createMediaStreamDestination"},
                   {"AudioWorkletNode", NULL},
                   {"PeriodicWave", "createPeriodicWave"},
                   {"AudioListener", NULL},
                   {"AudioParam", NULL}};
typedef struct AudioUnit AudioUnit;
typedef struct KeptSamples KeptSamples;

/* Direct form II transposed state and the frequency response use the same
 * normalized polynomials. The low/high-pass Q parameter is specified in dB. */
typedef struct {
  double a[20], b[20], memory[32][20];
  int n;
} AudioFilter;

struct AudioUnit {
  AudioFilter *filter;
  double *history;
  size_t cursor;
  int kind, inputs, outputs, started, ended, assigned, fixed, krate, fft;
  double value, min, max, start, stop, offset, duration, phase, scale;
  ZxValue self, context, links, events, buffer, curve, wave, real, imag, type;
  AudioUnit *params[9], *custom;
  ZxValue handle, planes;
  ZxValue script_input, script_output[2];
  unsigned block, input_channels, output_channels;
  uint64_t processed;
  int loop;
  double position, buffer_rate, buffer_duration, loop_start, loop_end;
  uint64_t stamp[32], advanced;
  ZxValue ring, track;
  float heard[2];
  int muted;
  double sample[32];
  KeptSamples *kept; /* the last quantum, for a worklet that heard it before others */
  /* For a worklet: what its processor made, and up to which frame. */
  ZxRuntime *runtime;
  OfflineContext *owner;
  float *quantum;
  char **names;
  uint64_t quantum_end;
  unsigned quantum_channels;
  unsigned char widths[32];
  int failed, idle;
};

static void audio_trace_unit(void *data, void (*mark)(ZxValue)) {
  AudioUnit *u = data;
  mark(u->self);
  mark(u->planes);
  mark(u->script_input);
  mark(u->script_output[0]);
  mark(u->script_output[1]);
  mark(u->context);
  mark(u->links);
  mark(u->events);
  mark(u->buffer);
  mark(u->wave);
  mark(u->curve);
  mark(u->real);
  mark(u->imag);
  mark(u->type);
  mark(u->ring);
  mark(u->track);
}

static void audio_free_unit(void *data) {
  AudioUnit *u = data;
  free(u->filter);
  free(u->history);
  free(u->kept);
  free(u->quantum);
  for (size_t i = 0; u->names && u->names[i]; i++) {
    free(u->names[i]);
  }
  free(u->names);
  free(u);
}

static const ZxClass audio_unit_class = {"Audio graph unit", audio_free_unit,
                                         audio_trace_unit};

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
  u->runtime = r;
  u->owner = ctx;
  u->context = context;
  u->stop = u->duration = INFINITY;
  u->curve = u->buffer = zx_null();
  u->scale = 1;
  ZxValue handle = zx_userdata(r, &audio_unit_class, u, zx_void());
  u->handle = handle;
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

static void audio_media_unit(ZxRuntime *, AudioUnit *, double, ZxValue);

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
        u->custom = NULL;
      }
    }
    return u->type;
  case AP_FFT:
    if (set) {
      unsigned n = webidl_uint32(r, v);
      if (n < 32 || n > 32768 || (n & (n - 1))) {
        dom_exception(r, "IndexSizeError", "Invalid FFT size");
      }
      free(u->history);
      u->history = calloc(2 * n, sizeof(double));
      if (!u->history) {
        zx_error("out of memory");
      }
      u->cursor = 0;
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
  u->custom = w;
  u->wave = wave;
  u->type = zx_utf8(r, "custom");
}

static int audio_scheduled(int k) {
  return k == AU_BUFFER || k == AU_CONSTANT || k == AU_OSC;
}

static void worklet_unit(ZxRuntime *, OfflineContext *, AudioUnit *, const ZxValue *,
                         size_t);

static ZxValue audio_make_unit(ZxRuntime *r, ZxValue context, int k,
                               const ZxValue *args, size_t n, int factory) {
  OfflineContext *ctx = audio_context_data(r, context);
  if (!ctx) {
    dom_exception(r, "TypeError", "Expected an audio context");
  }
  ZxValue opts = !factory && n ? args[0] : zx_void();
  ZxValue source = zx_void();
  if (k == AU_ELEMENT || k == AU_STREAM) {
    source = factory
                 ? args[0]
                 : init_field(r, opts, k == AU_ELEMENT ? "mediaElement" : "mediaStream",
                              zx_void());
  }
  if (k >= AU_ELEMENT && k <= AU_SINK && !ctx->live) {
    dom_exception(r, "TypeError", "Expected an AudioContext");
  }
  AudioUnit *u = audio_new_unit(r, ctx, context, k);
  ZxValue node = u->self;
#define OPT(key, initial) init_field(r, opts, key, initial)
#define PARAM(i, key, x, min, max) audio_parameter(r, ctx, u, i, opts, key, x, min, max)
#define NUM(key, x) put(r, node, key, OPT(key, zx_number(x)))
#define STR(key, x) put(r, node, key, OPT(key, zx_utf8(r, x)))
  if (k < AU_WAVE) {
    u->inputs = !audio_scheduled(k) && k != AU_ELEMENT && k != AU_STREAM;
    u->outputs = k != AU_SINK;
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
    if (k == AU_WORKLET) {
      if (n < 1) {
        dom_exception(r, "TypeError", "2 arguments required, but only 1 present.");
      }
      opts = n > 1 ? args[1] : zx_void();
      u->inputs = audio_count(r, OPT("numberOfInputs", zx_number(1)), 0, 32);
      u->outputs = audio_count(r, OPT("numberOfOutputs", zx_number(1)), 0, 32);
      if (!u->inputs && !u->outputs) {
        dom_exception(r, "NotSupportedError",
                      "AudioWorkletNode cannot be created: Number of inputs and number "
                      "of outputs cannot be both zero.");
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
  case AU_WORKLET:
    worklet_unit(r, ctx, u, args, n);
    break;
  case AU_SINK:
    put(r, node, "channelCountMode", OPT("channelCountMode", zx_utf8(r, "explicit")));
    /* fall through */
  case AU_ELEMENT:
  case AU_STREAM:
    audio_media_unit(r, u, ctx->rate, source);
    break;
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
    u->block = size;
    u->input_channels = n > 1 ? webidl_uint32(r, args[1]) : 2;
    u->output_channels = n > 2 ? webidl_uint32(r, args[2]) : 2;
    if (u->input_channels > 32 || u->output_channels > 32 ||
        (!u->input_channels && !u->output_channels)) {
      dom_exception(r, "IndexSizeError", "Invalid script processor channel count");
    }
    u->script_input = audio_channels(r, u->input_channels, size);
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

/* The timeline is sorted by time, with equal-time operations retaining
 * insertion order. Ramps describe the interval ending at the event. */
enum { AT_SET, AT_LINEAR, AT_EXP, AT_TARGET, AT_CURVE, AT_HOLD, AT_CANCEL };

static const char *const audio_automation[] = {
    "setValueAtTime",       "linearRampToValueAtTime", "exponentialRampToValueAtTime",
    "setTargetAtTime",      "setValueCurveAtTime",     "cancelAndHoldAtTime",
    "cancelScheduledValues"};

static double audio_interpolate(ZxValue data, double x) {
  int kind = 0;
  size_t n = 0;
  const float *v = zx_numeric_elements(data, &kind, &n);
  if (!v || !n || !isfinite(x)) {
    return 0;
  }
  if (x <= 0) {
    return v[0];
  }
  if (x >= n - 1) {
    return v[n - 1];
  }
  size_t i = (size_t)x;
  return v[i] + (v[i + 1] - v[i]) * (x - i);
}

static double audio_at(AudioUnit *p, double t) {
  double value = p->value, previous = 0;
  for (size_t i = 0; i < p->events.heap->length; i++) {
    ZxValue *e = p->events.heap->items[i].heap->items;
    int op = e[0].number;
    double time = e[1].number, end = e[2].number, duration = e[3].number;
    if (time > t) {
      if (op == AT_LINEAR || op == AT_EXP) {
        double k = (t - previous) / (time - previous);
        value = op == AT_EXP && value * end > 0 ? value * pow(end / value, k)
                                                : value + (end - value) * k;
      }
      break;
    }
    double until = t;
    if (i + 1 < p->events.heap->length) {
      until = fmin(t, p->events.heap->items[i + 1].heap->items[1].number);
    }
    if (op == AT_TARGET) {
      value = duration ? end + (value - end) * exp(-(until - time) / duration) : end;
    } else if (op == AT_CURVE) {
      value =
          audio_interpolate(e[4], (until - time) / duration * (audio_length(e[4]) - 1));
    } else {
      value = end;
    }
    previous = time;
  }
  return fmin(p->max, fmax(p->min, value));
}

static void audio_schedule(ZxRuntime *r, AudioUnit *p, int op, double time,
                           double value, double duration, ZxValue curve) {
  ZxValue events = p->events;
  size_t i = 0;
  while (i < events.heap->length &&
         events.heap->items[i].heap->items[1].number < time) {
    i++;
  }
  if (op >= AT_HOLD) {
    value = audio_at(p, time);
    int next =
        i < events.heap->length ? events.heap->items[i].heap->items[0].number : AT_SET;
    while (events.heap->length > i) {
      remove_index(events, events.heap->length - 1);
    }
    if (op == AT_CANCEL) {
      return;
    }
    op = next == AT_LINEAR || next == AT_EXP ? next : AT_SET;
  }
  while (i < events.heap->length &&
         events.heap->items[i].heap->items[1].number == time) {
    i++;
  }
  ZxValue fields[] = {zx_number(op), zx_number(time), zx_number(value),
                      zx_number(duration), curve};
  ZxValue item = zx_array(r, fields, 5);
  push(r, events, item);
  memmove(events.heap->items + i + 1, events.heap->items + i,
          (events.heap->length - i - 1) * sizeof item);
  events.heap->items[i] = item;
}

static ZxValue audio_automate(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  int op = args[0].number;
  ZxValue *a = args[1].heap->items;
  AudioUnit *p = audio_unit(r, a[0]);
  if (!p || p->kind != AU_PARAM) {
    dom_exception(r, "TypeError", "Expected AudioParam");
  }
  need_arguments(r, "AudioParam", audio_automation[op], args[1].heap->length - 1,
                 op >= AT_HOLD     ? 1
                 : op >= AT_TARGET ? 3
                                   : 2);
  double time = audio_finite(r, a[op >= AT_HOLD ? 1 : 2]), v = 0, duration = 0;
  ZxValue curve = zx_void();
  if (op == AT_TARGET || op == AT_CURVE) {
    duration = audio_finite(r, a[3]);
  }
  if (op < AT_CURVE) {
    v = audio_finite(r, a[1]);
  }
  if (time < 0 || duration < 0 || (op == AT_CURVE && duration == 0) ||
      (op == AT_EXP && v == 0)) {
    dom_exception(r, "RangeError",
                  "Invalid audio timeline interval or exponential endpoint");
  }
  if (op == AT_CURVE) {
    curve = audio_floats(r, a[1]);
    if (audio_length(curve) < 2) {
      dom_exception(r, "InvalidStateError", "Expected at least two curve samples");
    }
  }
  audio_schedule(r, p, op, time, v, duration, curve);
  return a[0];
}

/* Store incoming edges, including their port numbers, so connecting twice
 * does not double the signal and an AudioParam can receive modulation. */
static int audio_unlink(ZxValue inputs, ZxValue source, int output, int input,
                        int remove) {
  int found = 0;
  for (size_t i = inputs.heap->length; i; i--) {
    ZxValue *edge = inputs.heap->items[i - 1].heap->items;
    if (zx_same_value(edge[0], source) && (output < 0 || output == edge[1].number) &&
        (input < 0 || input == edge[2].number)) {
      found = 1;
      if (remove) {
        remove_index(inputs, i - 1);
      }
    }
  }
  return found;
}

static ZxValue audio_link(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  int connect = args[0].number;
  ZxValue *a = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  AudioUnit *src = audio_unit(r, a[0]);
  if (!src || src->kind >= AU_WAVE) {
    dom_exception(r, "TypeError", "Expected an audio node");
  }
  OfflineContext *ctx = audio_context_data(r, src->context);
  if (!connect && (!n || a[1].type == ZX_NUMBER)) {
    int output = n ? (int)webidl_uint32(r, a[1]) : -1;
    if (n && (unsigned)output >= (unsigned)src->outputs) {
      dom_exception(r, "IndexSizeError", "Output out of range");
    }
    audio_unlink(ctx->inputs, src->handle, output, -1, 1);
    for (size_t i = 0; i < ctx->graph.heap->length; i++) {
      AudioUnit *u = zx_userdata_data(ctx->graph.heap->items[i], &audio_unit_class);
      audio_unlink(u->links, src->handle, output, -1, 1);
    }
    return zx_void();
  }
  if (!n) {
    dom_exception(r, "TypeError", "Missing destination");
  }
  AudioUnit *dst = audio_unit(r, a[1]);
  int param = dst && dst->kind == AU_PARAM;
  if (dst ? !zx_same_value(src->context, dst->context)
          : !zx_same_value(a[1], ctx->destination)) {
    dom_exception(r, "InvalidAccessError", "Connections require a shared context");
  }
  int output = n > 1     ? (int)webidl_uint32(r, a[2])
               : connect ? 0
                         : -1,
      input = n > 2 && !param ? (int)webidl_uint32(r, a[3])
              : connect       ? 0
                              : -1;
  if ((n > 1 && (unsigned)output >= (unsigned)src->outputs) ||
      (!param && (connect || n > 2) &&
       (unsigned)input >= (unsigned)(dst ? dst->inputs : 1))) {
    dom_exception(r, "IndexSizeError", "Audio port out of range");
  }
  ZxValue list = dst ? dst->links : ctx->inputs;
  if (!audio_unlink(list, src->handle, output, input, !connect)) {
    if (!connect) {
      dom_exception(r, "InvalidAccessError", "No matching connection");
    }
    ZxValue fields[] = {src->handle, zx_number(output), zx_number(input)};
    push(r, list, zx_array(r, fields, 3));
  }
  return connect && !param ? a[1] : zx_void();
}

static ZxValue audio_control(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  int op = args[0].number;
  ZxValue *a = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  AudioUnit *u = audio_unit(r, a[0]);
  if (!u) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  if (op == 2) {
    if (!n || u->kind != AU_OSC) {
      dom_exception(r, "TypeError", "Expected oscillator and wave");
    }
    audio_wave_set(r, u, a[1]);
    return zx_void();
  }
  if (op >= 3) {
    if (u->kind != AU_PANNER && u->kind != AU_LISTENER) {
      dom_exception(r, "TypeError", "Illegal invocation");
    }
    int dim = op == 4 && u->kind == AU_LISTENER ? 6 : 3;
    double values[6];
    if (n < (size_t)dim) {
      dom_exception(r, "TypeError", "Missing coordinates");
    }
    for (int i = 0; i < dim; i++) {
      values[i] = audio_finite(r, a[i + 1]);
    }
    OfflineContext *ctx = audio_context_data(r, u->context);
    for (int i = 0; i < dim; i++) {
      audio_schedule(r, u->params[(op == 3 ? 0 : 3) + i], AT_SET,
                     ctx->frame / ctx->rate, values[i], 0, zx_void());
    }
    return zx_void();
  }
  if (!audio_scheduled(u->kind)) {
    dom_exception(r, "TypeError", "Expected scheduled source");
  }
  double when = n ? audio_finite(r, a[1]) : 0, offset = 0, duration = INFINITY;
  if (!op && u->kind == AU_BUFFER) {
    if (n > 1) {
      offset = audio_finite(r, a[2]);
    }
    if (n > 2) {
      duration = audio_finite(r, a[3]);
    }
  }
  if (when < 0 || offset < 0 || duration < 0) {
    dom_exception(r, "RangeError", "Negative source time");
  }
  if (op) {
    if (!u->started) {
      dom_exception(r, "InvalidStateError", "Source not started");
    }
    u->stop = when;
  } else {
    if (u->started) {
      dom_exception(r, "InvalidStateError", "Source already started");
    }
    u->started = 1;
    u->start = when;
    u->offset = offset;
    u->duration = duration;
    u->phase = offset;
  }
  return zx_void();
}

/* A source advances once per sample, including when its output fans out.
 * Each channel caches the current frame and breaks zero-delay cycles. */
static void audio_coefficients(ZxRuntime *r, AudioUnit *u, double rate) {
  if (!u->filter) {
    u->filter = calloc(1, sizeof(AudioFilter));
    if (!u->filter) {
      zx_error("out of memory");
    }
  }
  AudioFilter *f = u->filter;
  double *a = f->a, *b = f->b;
  if (u->kind == AU_IIR) {
    int kind = 0;
    size_t n = 0, m = 0;
    const float *ff = zx_numeric_elements(u->real, &kind, &n),
                *fb = zx_numeric_elements(u->imag, &kind, &m);
    f->n = n > m ? n : m;
    for (size_t i = 0; i < n; i++) {
      b[i] = ff[i];
    }
    for (size_t i = 0; i < m; i++) {
      a[i] = fb[i];
    }
  } else {
    f->n = 3;
    char type[64];
    member_name(field(r, u->self, "type"), type);
    double w = 6.283185307179586 *
               fmin(0.5, u->params[0]->value * exp2(u->params[1]->value / 1200) / rate),
           c = cos(w), s = sin(w), q = u->params[3]->value,
           A = pow(10, u->params[2]->value / 40);
    double alpha = s / (2 * (token_in("lowpass highpass", type) ? pow(10, q / 20)
                                                                : fmax(q, 1e-12)));
    a[0] = 1 + alpha;
    a[1] = -2 * c;
    a[2] = 1 - alpha;
    if (!strcmp(type, "bandpass")) {
      b[0] = alpha;
      b[1] = 0;
      b[2] = -alpha;
    } else if (!strcmp(type, "notch")) {
      b[0] = b[2] = 1;
      b[1] = -2 * c;
    } else if (!strcmp(type, "allpass")) {
      b[0] = a[2];
      b[1] = a[1];
      b[2] = a[0];
    } else if (!strcmp(type, "peaking")) {
      b[0] = 1 + alpha * A;
      b[1] = -2 * c;
      b[2] = 1 - alpha * A;
      a[0] = 1 + alpha / A;
      a[2] = 1 - alpha / A;
    } else if (token_in("lowshelf highshelf", type)) {
      int sign = !strcmp(type, "highshelf") ? 1 : -1;
      double t = s * sqrt(2 * A), p = A + 1, m = A - 1;
      b[0] = A * (p + sign * m * c + t);
      b[1] = -2 * A * (sign * m + p * c);
      b[2] = A * (p + sign * m * c - t);
      a[0] = p - sign * m * c + t;
      a[1] = 2 * (sign * m - p * c);
      a[2] = p - sign * m * c - t;
    } else {
      int sign = !strcmp(type, "highpass") ? 1 : -1;
      b[0] = b[2] = (1 + sign * c) / 2;
      b[1] = -sign * 2 * b[0];
    }
  }
  double divisor = a[0];
  for (int j = 0; j < f->n; j++) {
    a[j] /= divisor;
    b[j] /= divisor;
  }
}

static double audio_filter_sample(AudioFilter *f, unsigned channel, double x) {
  double *mem = f->memory[channel];
  double y = f->b[0] * x + mem[0];
  for (int i = 1; i < f->n; i++) {
    mem[i - 1] = mem[i] + f->b[i] * x - f->a[i] * y;
  }
  return y;
}

static ZxValue audio_response(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items;
  AudioUnit *u = audio_unit(r, a[0]);
  if (!u || (u->kind != AU_IIR && u->kind != AU_BIQUAD) || args[1].heap->length < 4) {
    dom_exception(r, "TypeError", "Expected filter and three arrays");
  }
  double rate = audio_context_data(r, u->context)->rate;
  audio_coefficients(r, u, rate);
  AudioFilter *f = u->filter;
  float *views[3];
  size_t n = 0;
  for (int i = 0; i < 3; i++) {
    int kind = 0;
    size_t length = 0;
    views[i] = (float *)zx_numeric_elements(a[i + 1], &kind, &length);
    if (kind != ZX_TA_F32 || !zx_buffer_fixed_private(zx_view_storage(a[i + 1])) ||
        (!views[i] && length)) {
      dom_exception(r, "TypeError", "Expected Float32Array");
    }
    if (i && n != length) {
      dom_exception(r, "InvalidAccessError", "Array lengths must match");
    }
    n = length;
  }
  for (size_t i = 0; i < n; i++) {
    double hz = views[0][i];
    if (!(hz >= 0 && hz <= rate / 2)) {
      views[1][i] = views[2][i] = NAN;
      continue;
    }
    double ar = 0, ai = 0, br = 0, bi = 0;
    for (int j = 0; j < f->n; j++) {
      double w = -6.283185307179586 * hz * j / rate, c = cos(w), s = sin(w);
      ar += f->a[j] * c;
      ai += f->a[j] * s;
      br += f->b[j] * c;
      bi += f->b[j] * s;
    }
    views[1][i] = hypot(br, bi) / hypot(ar, ai);
    views[2][i] = atan2(bi * ar - br * ai, br * ar + bi * ai);
  }
  return zx_void();
}

/* Blackman window and in-place radix-two transform of the last fftSize samples. */
static void audio_fft(double *re, double *im, size_t n) {
  for (size_t i = 1, j = 0; i < n; i++) {
    size_t k = n >> 1;
    while (j & k) {
      j ^= k;
      k >>= 1;
    }
    j |= k;
    if (j > i) {
      double tmp = re[i];
      re[i] = re[j];
      re[j] = tmp;
    }
  }
  for (size_t step = 2; step <= n; step *= 2) {
    for (size_t j = 0; j < step / 2; j++) {
      double w = -6.283185307179586 * j / step, c = cos(w), s = sin(w);
      for (size_t i = j; i < n; i += step) {
        size_t k = i + step / 2;
        double x = c * re[k] - s * im[k], y = s * re[k] + c * im[k];
        re[k] = re[i] - x;
        im[k] = im[i] - y;
        re[i] += x;
        im[i] += y;
      }
    }
  }
}

static ZxValue audio_analyse(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  int op = args[0].number, frequency = !(op & 1), bytes = op < 2;
  ZxValue *a = args[1].heap->items;
  AudioUnit *u = audio_unit(r, a[0]);
  if (!u || u->kind != AU_ANALYSER || args[1].heap->length < 2) {
    dom_exception(r, "TypeError", "Expected analyser and output view");
  }
  double min = field(r, u->self, "minDecibels").number,
         max = field(r, u->self, "maxDecibels").number,
         smoothing = field(r, u->self, "smoothingTimeConstant").number;
  size_t n = u->fft, length = 0;
  int kind = 0;
  void *out = (void *)zx_numeric_elements(a[1], &kind, &length);
  if (kind != (bytes ? ZX_TA_U8 : ZX_TA_F32) ||
      !zx_buffer_fixed_private(zx_view_storage(a[1])) || (!out && length)) {
    dom_exception(r, "TypeError", "Invalid analyser output");
  }
  size_t limit = frequency ? n / 2 : n;
  if (length > limit) {
    length = limit;
  }
  double *re = calloc(2 * n, sizeof *re);
  if (!re) {
    zx_error("out of memory");
  }
  double *im = re + n;
  for (size_t i = 0; i < n; i++) {
    double phase = 6.283185307179586 * i / n;
    re[i] = u->history[(u->cursor + i) % n];
    if (frequency) {
      re[i] *= 0.42 - 0.5 * cos(phase) + 0.08 * cos(2 * phase);
    }
  }
  if (frequency) {
    audio_fft(re, im, n);
  }
  for (size_t i = 0; i < length; i++) {
    double v = re[i];
    if (frequency) {
      double amp =
          smoothing * u->history[n + i] + (1 - smoothing) * hypot(re[i], im[i]) / n;
      u->history[n + i] = amp;
      v = 20 * log10(amp);
    }
    if (bytes) {
      ((unsigned char *)out)[i] =
          fmax(0, fmin(255, frequency ? 255 * (v - min) / (max - min) : 128 * (v + 1)));
    } else {
      ((float *)out)[i] = v;
    }
  }
  free(re);
  return zx_void();
}

static double audio_fourier(AudioUnit *w, double phase) {
  int kind = 0;
  size_t n = 0, m = 0;
  const float *a = zx_numeric_elements(w->real, &kind, &n),
              *b = zx_numeric_elements(w->imag, &kind, &m);
  double sum = 0;
  if (!n && !m) {
    return sin(phase);
  }
  for (size_t i = 1; i < n; i++) {
    sum += a[i] * cos(phase * i);
  }
  for (size_t i = 1; i < m; i++) {
    sum += b[i] * sin(phase * i);
  }
  return sum;
}

static double audio_oscillator(AudioUnit *u, double phase) {
  const double tau = 6.283185307179586;
  if (u->custom) {
    AudioUnit *w = u->custom;
    if (w->scale == 0) {
      double peak = 0;
      for (int k = 0; k < 2048; k++) {
        peak = fmax(peak, fabs(audio_fourier(w, tau * k / 2048)));
      }
      w->scale = peak ? 1 / peak : 1;
    }
    return w->scale * audio_fourier(w, tau * phase);
  }
  char type[64];
  member_name(u->type, type);
  if (!strcmp(type, "square")) {
    return phase < 0.5 ? 1 : -1;
  }
  if (!strcmp(type, "triangle")) {
    return 1 - 4 * fabs(phase - floor(phase + 0.25) - 0.25);
  }
  if (!strcmp(type, "sawtooth")) {
    return 2 * (phase - floor(phase + 0.5));
  }
  return sin(phase * tau);
}

typedef struct {
  double rate;
  uint64_t frame;
  unsigned channel, depth;
  int keep; /* a worklet looks ahead, which others go through later */
} AudioClock;

static double audio_sample(AudioUnit *, AudioClock);
static double worklet_sample(AudioUnit *, int, AudioClock);

static double audio_mix(ZxValue links, AudioClock clock, int input) {
  double sample = 0;
  for (size_t i = 0; i < links.heap->length; i++) {
    ZxValue *edge = links.heap->items[i].heap->items;
    if (input >= 0 && edge[2].number != input) {
      continue;
    }
    AudioUnit *src = zx_userdata_data(edge[0], &audio_unit_class);
    AudioClock c = clock;
    if (src->kind == AU_SPLIT) {
      c.channel = edge[1].number;
    }
    sample += src->kind == AU_WORKLET ? worklet_sample(src, (int)edge[1].number, c)
                                      : audio_sample(src, c);
  }
  return sample;
}

static double audio_compute(AudioUnit *u, AudioClock clock) {
  unsigned ch = clock.channel;
  if (ch >= 32 || clock.depth++ >= 256) {
    return 0;
  }
  if (u->stamp[ch] == clock.frame + 1) {
    return u->sample[ch];
  }
  u->stamp[ch] = clock.frame + 1;
  u->sample[ch] = 0;
  double time = clock.frame / clock.rate, x = 0;
  if (u->ring.type != ZX_VOID && u->kind != AU_SINK) {
    if (u->advanced != clock.frame + 1) {
      u->advanced = clock.frame + 1;
      if (!audio_ring_read(zx_userdata_data(u->ring, &audio_ring_class), &u->position,
                           clock.rate, u->heard) ||
          u->muted) {
        u->heard[0] = u->heard[1] = 0;
      }
    }
    x = ch < 2 ? u->heard[ch] : 0;
  } else if (u->kind == AU_PARAM) {
    double at =
        u->krate ? (clock.frame / RENDER_QUANTUM * RENDER_QUANTUM) / clock.rate : time;
    x = audio_at(u, at) + audio_mix(u->links, clock, -1);
  } else if (audio_scheduled(u->kind)) {
    if (!u->started || time < u->start || time >= u->stop ||
        time - u->start >= u->duration) {
      return 0;
    }
    if (u->kind == AU_CONSTANT) {
      x = audio_sample(u->params[0], clock);
    } else {
      if (u->advanced != clock.frame + 1) {
        u->advanced = clock.frame + 1;
        u->position = u->phase;
        double rate = audio_sample(u->params[0], clock) *
                      exp2(audio_sample(u->params[1], clock) / 1200);
        u->phase += rate / clock.rate;
        if (u->kind == AU_OSC) {
          u->phase -= floor(u->phase);
        }
      }
      if (u->kind == AU_OSC) {
        x = audio_oscillator(u, u->position);
      } else if (u->planes.type == ZX_ARRAY) {
        ZxHeap *planes = u->planes.heap;
        double pos = u->position;
        if (u->loop && pos >= u->loop_end && u->loop_end > u->loop_start) {
          pos = u->loop_start + fmod(pos - u->loop_start, u->loop_end - u->loop_start);
        }
        if (pos >= 0 && pos < u->buffer_duration &&
            (planes->length == 1 || ch < planes->length)) {
          x = audio_interpolate(planes->items[planes->length == 1 ? 0 : ch],
                                pos * u->buffer_rate);
        }
      }
    }
  } else {
    if (u->kind == AU_SCRIPT) {
      size_t index = clock.frame % u->block;
      if (u->processed != clock.frame + 1) {
        u->processed = clock.frame + 1;
        for (unsigned i = 0; i < u->input_channels; i++) {
          AudioClock input = clock;
          input.channel = i;
          double sample = audio_mix(u->links, input, -1);
          size_t length = 0;
          int kind = 0;
          float *plane = (float *)zx_numeric_elements(u->script_input.heap->items[i],
                                                      &kind, &length);
          if (plane && index < length) {
            plane[index] = sample;
          }
        }
      }
      ZxValue output = u->script_output[(clock.frame / u->block) % 2];
      if (output.type == ZX_ARRAY && output.heap->length &&
          (output.heap->length == 1 || ch < output.heap->length)) {
        x = audio_interpolate(output.heap->items[output.heap->length == 1 ? 0 : ch],
                              index);
      }
    } else {
      x = audio_mix(u->links, clock, u->kind == AU_MERGE ? (int)ch : -1);
    }
    if (u->filter) {
      x = audio_filter_sample(u->filter, ch, x);
    }
    if (u->kind == AU_ANALYSER && !ch && u->history) {
      u->history[u->cursor] = x;
      u->cursor = (u->cursor + 1) % u->fft;
    }
    if (u->kind == AU_GAIN) {
      x *= audio_sample(u->params[0], clock);
    }
    if (u->kind == AU_STEREO) {
      double angle = (1 + audio_sample(u->params[0], clock)) * 0.7853981633974483;
      x *= ch ? sin(angle) : cos(angle);
    }
    if (u->kind == AU_SHAPER && u->curve.type != ZX_NULL) {
      x = audio_interpolate(u->curve, (x + 1) * 0.5 * (audio_length(u->curve) - 1));
    }
  }
  u->sample[ch] = x;
  return x;
}

#include "dom_worklet_node.h"

static double audio_sample(AudioUnit *u, AudioClock clock) {
  if (clock.keep && !u->kept) {
    u->kept = calloc(1, sizeof *u->kept);
    if (!u->kept) {
      zx_error("out of memory");
    }
  }
  if (!u->kept || clock.channel >= WORKLET_KEPT_CHANNELS) {
    return audio_compute(u, clock);
  }
  size_t slot = clock.frame % RENDER_QUANTUM;
  if (u->kept->stamp[clock.channel][slot] != clock.frame + 1) {
    double value = audio_compute(u, clock);
    u->kept->value[clock.channel][slot] = value;
    u->kept->stamp[clock.channel][slot] = clock.frame + 1;
  }
  return u->kept->value[clock.channel][slot];
}

/* Dispatch between quanta, after the graph walk. The output is consumed
 * when the same slot in the double buffer is next played. */
static void audio_script_block(ZxRuntime *r, OfflineContext *ctx, AudioUnit *u) {
  ZxValue event = new_event(r, "AudioProcessingEvent", "audioprocess");
  ZxRoots roots = {r->roots, &event, 1};
  r->roots = &roots;
  AudioFormat spec = {u->input_channels, u->block, ctx->rate};
  set_part(r, event, "inputBuffer",
           audio_buffer(r, ctx->buffer_proto, spec, u->script_input));
  u->script_input = audio_channels(r, u->input_channels, u->block);
  unsigned slot = (u->processed / u->block - 1) % 2;
  spec.channels = u->output_channels;
  u->script_output[slot] = audio_channels(r, u->output_channels, u->block);
  set_part(r, event, "outputBuffer",
           audio_buffer(r, ctx->buffer_proto, spec, u->script_output[slot]));
  set_part(r, event, "playbackTime", zx_number((u->processed + u->block) / ctx->rate));
  dispatch_event(r, u->self, event);
  r->roots = roots.parent;
}

/* What a playing context computes although nothing leads from it to the speakers:
 * streams that other parts of the page hear, and analysers that a page looks at. */
static void audio_pull(AudioUnit *u, AudioClock clock) {
  if (u->kind == AU_WORKLET) {
    if (clock.frame >= u->quantum_end) {
      worklet_run(u, clock.frame, clock.rate);
    }
  } else if (u->kind == AU_SINK) {
    float frame[2];
    for (clock.channel = 0; clock.channel < 2; clock.channel++) {
      frame[clock.channel] = audio_mix(u->links, clock, -1);
    }
    audio_ring_write(zx_userdata_data(u->ring, &audio_ring_class), frame);
  } else {
    audio_sample(u, clock);
  }
}

/* A source that has ended never sounds again. A page that plays for hours would
 * otherwise walk past every one it ever started. */
static void audio_forget(OfflineContext *ctx, AudioUnit *gone) {
  ZxValue handle = gone->handle;
  audio_unlink(ctx->inputs, handle, -1, -1, 1);
  for (size_t i = ctx->graph.heap->length; i; i--) {
    AudioUnit *u = zx_userdata_data(ctx->graph.heap->items[i - 1], &audio_unit_class);
    int own = u == gone;
    for (size_t p = 0; p < sizeof gone->params / sizeof *gone->params; p++) {
      own |= u == gone->params[p];
    }
    if (own) {
      remove_index(ctx->graph, i - 1);
    } else {
      audio_unlink(u->links, handle, -1, -1, 1);
    }
  }
}

static void audio_render_graph(ZxRuntime *r, OfflineContext *ctx, size_t frames) {
  AudioUnit *pulled[64];
  size_t pulls = 0;
  for (size_t i = 0; i < ctx->graph.heap->length; i++) {
    AudioUnit *u = zx_userdata_data(ctx->graph.heap->items[i], &audio_unit_class);
    if (u->kind == AU_IIR || u->kind == AU_BIQUAD) {
      audio_coefficients(r, u, ctx->rate);
    }
    if (u->track.type == ZX_OBJECT) {
      u->muted = !zx_truth(field(r, u->track, "enabled")) ||
                 zx_truth(field(r, u->track, "ended"));
    }
    if (pulls < 64 && u->kind == AU_WORKLET && (!u->outputs || u->links.heap->length)) {
      pulled[pulls++] = u;
    }
    if (ctx->live && pulls < 64 &&
        (u->kind == AU_SINK ||
         ((u->kind == AU_ANALYSER || u->kind == AU_SCRIPT) && u->links.heap->length))) {
      pulled[pulls++] = u;
    }
    if (u->kind == AU_BUFFER && u->buffer.type != ZX_NULL) {
      ZxValue data = audio_buffer_data(r, u->buffer);
      if (data.type != ZX_ARRAY) {
        continue;
      }
      u->planes = data.heap->items[BUFFER_PLANES];
      u->buffer_duration = data.heap->items[BUFFER_DURATION].number;
      u->buffer_rate = data.heap->items[BUFFER_RATE].number;
      u->loop = zx_truth(field(r, u->self, "loop"));
      u->loop_start = fmax(0, field(r, u->self, "loopStart").number);
      u->loop_end = field(r, u->self, "loopEnd").number;
      if (u->loop_end <= u->loop_start || u->loop_end > u->buffer_duration) {
        u->loop_end = u->buffer_duration;
      }
    }
  }
  for (size_t i = 0; i < frames; i++) {
    for (unsigned ch = 0; ch < ctx->channels; ch++) {
      AudioClock clock = {ctx->rate, ctx->frame + i, ch, 0, 0};
      double x = audio_mix(ctx->inputs, clock, -1);
      zx_set(r, ctx->planes.heap->items[ch], zx_number(clock.frame - ctx->base),
             zx_number(x));
    }
    for (size_t p = 0; p < pulls; p++) {
      audio_pull(pulled[p], (AudioClock){ctx->rate, ctx->frame + i, 0, 0, 0});
    }
  }
  for (size_t i = 0; i < ctx->graph.heap->length; i++) {
    AudioUnit *u = zx_userdata_data(ctx->graph.heap->items[i], &audio_unit_class);
    if (u->kind == AU_SCRIPT && u->processed == ctx->frame + frames &&
        !(u->processed % u->block)) {
      audio_script_block(r, ctx, u);
    }
    if (!u->started || u->ended) {
      continue;
    }
    double end = fmin(u->stop, u->start + u->duration);
    if (u->kind == AU_BUFFER && !u->loop && u->phase >= u->buffer_duration) {
      end = fmin(end, u->start);
    }
    if (end <= (ctx->frame + frames) / ctx->rate) {
      u->ended = 1;
      queue_event(r, u->self, new_event(r, "Event", "ended"));
      if (ctx->live) {
        audio_forget(ctx, u);
        i = 0;
      }
    }
  }
}

static ZxValue audio_interfaces(ZxRuntime *r, ZxValue fields, ZxValue base,
                                ZxValue node) {
  ZxValue scheduled = audio_interface(r, fields, "AudioScheduledSourceNode");
  link_parent(r, scheduled, node);
  put(r, node, "connect", receiver_function(r, audio_link, zx_number(1), "connect", 1));
  put(r, node, "disconnect",
      receiver_function(r, audio_link, zx_number(0), "disconnect", 0));
  put(r, scheduled, "start",
      receiver_function(r, audio_control, zx_number(0), "start", 0));
  put(r, scheduled, "stop",
      receiver_function(r, audio_control, zx_number(1), "stop", 0));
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
    int required = k == AU_SCRIPT || k >= AU_LISTENER ? 0
                   : k == AU_IIR || (k >= AU_ELEMENT && k <= AU_WORKLET && k != AU_SINK)
                       ? 2
                       : 1;
    define_with(r, ctor, zx_utf8(r, "length"),
                property_of(r, zx_number(required), 0, 0));
    ZxValue proto = field(r, ctor, "prototype");
    push(r, protos, proto);
    if (k < AU_WAVE) {
      link_parent(r, proto, audio_scheduled(k) ? scheduled : node);
    }
    if (method && (k < AU_ELEMENT || k > AU_SINK)) {
      put(r, base, method,
          receiver_function(r, audio_factory, id, method,
                            k == AU_IIR || k == AU_WAVE ? 2 : 0));
    }
    if (k == AU_PANNER || k == AU_LISTENER) {
      put(r, proto, "setPosition",
          receiver_function(r, audio_control, zx_number(3), "setPosition", 3));
      put(r, proto, "setOrientation",
          receiver_function(r, audio_control, zx_number(4), "setOrientation",
                            k == AU_PANNER ? 3 : 6));
    }
    if (k == AU_OSC) {
      put(r, proto, "setPeriodicWave",
          receiver_function(r, audio_control, zx_number(2), "setPeriodicWave", 1));
    }
    if (k == AU_PARAM) {
      for (int op = AT_SET; op <= AT_CANCEL; op++) {
        put(r, proto, audio_automation[op],
            receiver_function(r, audio_automate, zx_number(op), audio_automation[op],
                              op >= AT_HOLD     ? 1
                              : op >= AT_TARGET ? 3
                                                : 2));
      }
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
    if (k == AU_IIR || k == AU_BIQUAD) {
      put(r, proto, "getFrequencyResponse",
          receiver_function(r, audio_response, id, "getFrequencyResponse", 3));
    }
    if (k == AU_ANALYSER) {
      const char *methods[] = {"getByteFrequencyData", "getByteTimeDomainData",
                               "getFloatFrequencyData", "getFloatTimeDomainData"};
      for (int j = 0; j < 4; j++) {
        put(r, proto, methods[j],
            receiver_function(r, audio_analyse, zx_number(j), methods[j], 1));
      }
      audio_accessor(r, proto, "fftSize", AP_FFT);
      audio_accessor(r, proto, "frequencyBinCount", AP_BINS);
    }
  }
  webidl_getter(r, base, "listener", audio_listener, 0);
  r->roots = roots.parent;
  return protos;
}

static void live_audio_globals(ZxRuntime *, ZxValue, const ZxValue *, ZxValue);

static void audio_globals(ZxRuntime *r, ZxValue fields) {
  ZxValue buffer = audio_buffer_interface(r, fields);
  ZxValue base = audio_interface(r, fields, "BaseAudioContext");
  put(r, base, "decodeAudioData",
      receiver_function(r, audio_decode, zx_void(), "decodeAudioData", 1));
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
  ZxValue worklet = webidl_interface(r, fields, "Worklet");
  ZxValue audio = webidl_interface(r, fields, "AudioWorklet");
  link_parent(r, audio, worklet);
  ZxValue captured[] = {buffer, output, audio_interfaces(r, fields, base, node), audio};
  ZxValue ctor = zx_native_closure(r, offline_context, captured, 4);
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
  live_audio_globals(r, fields, captured, base);
}
