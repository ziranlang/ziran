/* AudioWorkletNode. Its processor lives in the realm of the worklet and makes sound for
 * a quantum at a time, so that the graph computes the inputs for that long ahead. */
enum { WORKLET_KEPT_CHANNELS = 8 };

struct KeptSamples {
  uint64_t stamp[WORKLET_KEPT_CHANNELS][RENDER_QUANTUM];
  double value[WORKLET_KEPT_CHANNELS][RENDER_QUANTUM];
};

/* What the scripts of a worklet share with the engine. */
static ZxValue worklet_part(ZxRuntime *child, const char *name) {
  return field(child, child->root, name);
}

static Node *active_page(ZxRuntime *);
static unsigned audio_links_width(ZxValue links, int input, int depth);

/* How many channels the sound at OUTPUT of U has. */
static unsigned audio_width(const AudioUnit *u, int output, int depth) {
  switch (u->kind) {
  case AU_OSC:
  case AU_CONSTANT:
  case AU_SPLIT:
    return 1;
  case AU_BUFFER:
    return u->planes.type == ZX_ARRAY ? (unsigned)u->planes.heap->length : 1;
  case AU_MERGE:
    return (unsigned)u->inputs;
  case AU_STEREO:
  case AU_PANNER:
  case AU_ELEMENT:
  case AU_STREAM:
    return 2;
  case AU_SCRIPT:
    return u->output_channels;
  case AU_WORKLET:
    return u->widths[output];
  default:
    return depth > 64 ? 1
                      : (unsigned)fmax(1, audio_links_width(u->links, -1, depth + 1));
  }
}

/* The same for the sound that comes in at INPUT. 0 if nothing leads there. */
static unsigned audio_links_width(ZxValue links, int input, int depth) {
  unsigned width = 0;
  for (size_t i = 0; i < links.heap->length; i++) {
    ZxValue *edge = links.heap->items[i].heap->items;
    if (input < 0 || edge[2].number == input) {
      AudioUnit *u = zx_userdata_data(edge[0], &audio_unit_class);
      unsigned own = audio_width(u, (int)edge[1].number, depth);
      width = own > width ? own : width;
    }
  }
  return width > 32 ? 32 : width;
}

static void worklet_failed(AudioUnit *u, ZxRuntime *child, ZxValue problem) {
  ZxRuntime *r = u->runtime;
  u->failed = 1;
  ZxValue event = new_event(r, "ErrorEvent", "processorerror");
  ZxValue text =
      zx_binary(child, 0, zx_utf8(child, "Uncaught "), zx_text(child, problem));
  set_part(r, event, "message", worker_copy(r, text));
  queue_event(r, u->self, event);
}

/* Calls the processor of U for the quantum that starts at FRAME. */
static void worklet_run(AudioUnit *u, uint64_t frame, double rate) {
  u->quantum_end = frame + RENDER_QUANTUM;
  memset(u->quantum, 0, u->quantum_channels * RENDER_QUANTUM * sizeof *u->quantum);
  WorkerRealm *w = zx_userdata_data(u->owner->realm, &worker_class);
  if (u->failed || !w || (u->idle && !u->links.heap->length)) {
    return;
  }
  ZxRuntime *child = &w->runtime;
  ZxValue args[] = {
      field(child, worklet_part(child, "instances").heap->items[u->block], "processor"),
      zx_array(child, NULL, 0), zx_array(child, NULL, 0),
      zx_object(child, NULL, NULL, 0), zx_void()};
  ZxRoots roots = {child->roots, args, 5};
  child->roots = &roots;
  for (int i = 0; i < u->inputs; i++) {
    unsigned width = audio_links_width(u->links, i, 0);
    ZxValue planes = audio_channels(child, width, RENDER_QUANTUM);
    push(child, args[1], planes);
    float *to[32];
    for (unsigned ch = 0; ch < width; ch++) {
      int kind;
      size_t length;
      to[ch] = (float *)zx_numeric_elements(planes.heap->items[ch], &kind, &length);
    }
    /* Two channels at least, so that sources go on only once for a frame. */
    for (unsigned f = 0; width && f < RENDER_QUANTUM; f++) {
      for (unsigned ch = 0; ch < 2 || ch < width; ch++) {
        AudioClock clock = {rate, frame + f, ch, 0, 1};
        double sample = audio_mix(u->links, clock, i);
        if (ch < width) {
          to[ch][f] = (float)sample;
        }
      }
    }
  }
  if (u->fixed) {
    unsigned width = audio_links_width(u->links, 0, 0);
    u->widths[0] = (unsigned char)(width ? width : 1);
  }
  for (int i = 0; i < u->outputs; i++) {
    push(child, args[2], audio_channels(child, u->widths[i], RENDER_QUANTUM));
  }
  for (size_t p = 0; p < u->real.heap->length; p++) {
    AudioUnit *param = zx_userdata_data(u->real.heap->items[p], &audio_unit_class);
    float values[RENDER_QUANTUM];
    int changes = 0;
    for (size_t f = 0; f < RENDER_QUANTUM; f++) {
      values[f] = (float)audio_sample(param, (AudioClock){rate, frame + f, 0, 0, 1});
      changes |= values[f] != values[0];
    }
    /* One value stands for a quantum in which nothing changes. */
    size_t size = changes && !param->krate ? RENDER_QUANTUM : 1;
    put(child, args[3], u->names[p], zx_numeric_array(child, ZX_TA_F32, values, size));
  }
  int ok = zx_protected_call(child, worklet_part(child, "run"), args, 4, &args[4]);
  zx_raise_runtime(u->runtime);
  u->idle = ok && !zx_truth(args[4]);
  if (!ok) {
    worklet_failed(u, child, args[4]);
  }
  float *to = u->quantum;
  for (int i = 0; ok && i < u->outputs; i++) {
    ZxValue output = zx_get(child, args[2], zx_number(i));
    for (unsigned ch = 0; ch < u->widths[i]; ch++, to += RENDER_QUANTUM) {
      int kind = 0;
      size_t length = 0;
      const float *from =
          output.type == ZX_ARRAY && ch < output.heap->length
              ? zx_numeric_elements(output.heap->items[ch], &kind, &length)
              : NULL;
      if (from && kind == ZX_TA_F32) {
        memcpy(to, from,
               (length < RENDER_QUANTUM ? length : RENDER_QUANTUM) * sizeof *to);
      }
    }
  }
  child->roots = roots.parent;
}

static double worklet_sample(AudioUnit *u, int output, AudioClock clock) {
  if (clock.depth >= 256) {
    return 0;
  }
  if (clock.frame >= u->quantum_end) {
    worklet_run(u, clock.frame - clock.frame % RENDER_QUANTUM, clock.rate);
  }
  unsigned first = 0, width = u->widths[output];
  for (int i = 0; i < output; i++) {
    first += u->widths[i];
  }
  unsigned ch = width == 1 && clock.channel < 2 ? 0 : clock.channel;
  return ch < width
             ? u->quantum[(first + ch) * RENDER_QUANTUM + clock.frame % RENDER_QUANTUM]
             : 0;
}

/* Sets up the unit U for the processor ARGS[0] with the options ARGS[1]. */
static void worklet_unit(ZxRuntime *r, OfflineContext *ctx, AudioUnit *u,
                         const ZxValue *args, size_t count) {
  ZxValue node = u->self, options = count > 1 ? args[1] : zx_void();
  WorkerRealm *w = zx_userdata_data(ctx->realm, &worker_class);
  ZxRuntime *child = w ? &w->runtime : NULL;
  ZxValue name = count ? zx_text(r, args[0]) : zx_void();
  ZxValue entry =
      w ? zx_get(child, worklet_part(child, "registry"), worker_copy(child, name))
        : zx_void();
  if (entry.type != ZX_ARRAY) {
    dom_exception(r, "InvalidStateError",
                  "AudioWorkletNode cannot be created: The node name is not defined in "
                  "AudioWorkletGlobalScope.");
  }
  ZxValue widths = init_field(r, options, "outputChannelCount", zx_void());
  if (widths.type != ZX_VOID &&
      (widths.type != ZX_ARRAY || widths.heap->length != (size_t)u->outputs)) {
    dom_exception(r, "IndexSizeError",
                  "Length of specified 'outputChannelCount' does not match the given "
                  "number of outputs.");
  }
  for (int i = 0; i < u->outputs; i++) {
    u->widths[i] = widths.type == ZX_ARRAY
                       ? (unsigned char)audio_count(r, widths.heap->items[i], 1, 32)
                       : 1;
    u->quantum_channels += u->widths[i];
  }
  /* An output of a node with one input follows that, if the page asks for nothing. */
  u->fixed = widths.type != ZX_ARRAY && u->inputs == 1 && u->outputs == 1;
  if (u->fixed) {
    u->quantum_channels = 32;
  }
  u->quantum = calloc(u->quantum_channels + 1, RENDER_QUANTUM * sizeof *u->quantum);
  if (!u->quantum) {
    zx_error("out of memory");
  }
  ZxValue given = init_field(r, options, "parameterData", zx_void());
  ZxValue described = worker_copy(r, entry.heap->items[1]);
  size_t total = described.heap->length;
  ZxValue names = zx_array(r, NULL, 0), units = zx_array(r, NULL, 0);
  u->real = zx_array(r, NULL, 0);
  u->names = calloc(total + 1, sizeof *u->names);
  if (!u->names) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < total; i++) {
    /* name, initial value, least, greatest, whether it holds for a quantum */
    ZxValue *part = described.heap->items[i].heap->items;
    AudioUnit *p = audio_new_unit(r, ctx, u->context, AU_PARAM);
    p->min = part[2].number;
    p->max = part[3].number;
    p->krate = zx_truth(part[4]);
    ZxValue value = webidl_object(given) ? zx_get(r, given, part[0]) : zx_void();
    p->value = (float)fmax(
        p->min,
        fmin(p->max, value.type == ZX_VOID ? part[1].number : audio_finite(r, value)));
    define_hidden(r, p->self, "defaultValue", zx_number((float)part[1].number), 0);
    define_hidden(r, p->self, "minValue", zx_number((float)p->min), 0);
    define_hidden(r, p->self, "maxValue", zx_number((float)p->max), 0);
    push(r, u->real, p->handle);
    push(r, names, part[0]);
    push(r, units, p->self);
    u->names[i] = zx_to_utf8(r, part[0]);
  }
  ZxValue lists[] = {names, units};
  define_hidden(r, node, "parameters",
                zx_call(r, library_value(r, active_page(r), "_paramMap"), lists, 2), 0);
  ZxValue channel = message_channel(r, zx_void(), NULL, 0),
          peer = field(r, channel, "port2");
  define_hidden(r, node, "port", field(r, channel, "port1"), 0);
  put(r, node, "onprocessorerror", zx_null());
  size_t index = w->endpoints.heap->length;
  push(r, w->endpoints, peer);
  ZxValue copy = zx_object(r, NULL, NULL, 0);
  put(r, copy, "numberOfInputs", zx_number(u->inputs));
  put(r, copy, "numberOfOutputs", zx_number(u->outputs));
  if (widths.type != ZX_VOID) {
    put(r, copy, "outputChannelCount", widths);
  }
  put(r, copy, "parameterData",
      webidl_object(given) ? given : zx_object(r, NULL, NULL, 0));
  put(r, copy, "processorOptions",
      init_field(r, options, "processorOptions", zx_object(r, NULL, NULL, 0)));
  ZxValue instances = worklet_part(child, "instances");
  ZxValue instance = zx_object(child, NULL, NULL, 0);
  u->block = (unsigned)instances.heap->length;
  push(child, instances, instance);
  put(child, instance, "options", worker_copy(child, copy));
  put(child, instance, "port", connect_worker(w, index, peer));
  ZxValue call[] = {name.type == ZX_VOID ? name : worker_copy(child, name), instance},
          result;
  int ok = zx_protected_call(child, worklet_part(child, "make"), call, 2, &result);
  zx_raise_runtime(r);
  if (!ok) {
    worklet_failed(u, child, result);
  }
  schedule_worker(w, 0);
}
