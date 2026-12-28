/* Buffer construction, createBuffer and offline rendering all expose the same
 * per-channel Float32Array objects. Only the samples, not the frame count,
 * can be changed or detached through those views. */
typedef struct {
  unsigned channels;
  uint32_t frames;
  double rate;
} AudioFormat;

enum {
  BUFFER_RATE,
  BUFFER_LENGTH,
  BUFFER_DURATION,
  BUFFER_WIDTH,
  BUFFER_PLANES,
  BUFFER_FROM,
  BUFFER_TO
};

static const char *const buffer_names[] = {
    "sampleRate",     "length",          "duration",     "numberOfChannels",
    "getChannelData", "copyFromChannel", "copyToChannel"};

static uint32_t audio_index(ZxRuntime *r, ZxValue value) {
  double n = webidl_number(r, value).number;
  if (!isfinite(n)) {
    return 0;
  }
  n = fmod(trunc(n), 4294967296.0);
  return (uint32_t)(n < 0 ? n + 4294967296.0 : n);
}

static AudioFormat audio_format(ZxRuntime *r, const ZxValue *args, size_t count,
                                int dictionary) {
  AudioFormat spec;
  ZxValue rate;
  if (dictionary) {
    if (!count || !webidl_object(args[0])) {
      dom_exception(r, "TypeError", "Expected audio options.");
    }
    /* Get and convert each dictionary member before reading the next. */
    ZxValue length = field(r, args[0], "length");
    if (length.type == ZX_VOID) {
      dom_exception(r, "TypeError", "Missing length.");
    }
    spec.frames = audio_index(r, length);
    ZxValue channels = field(r, args[0], "numberOfChannels");
    spec.channels = channels.type == ZX_VOID ? 1 : audio_index(r, channels);
    rate = field(r, args[0], "sampleRate");
  } else {
    if (count < 3) {
      dom_exception(r, "TypeError", "Expected channels, length and sample rate.");
    }
    spec.channels = audio_index(r, args[0]);
    spec.frames = audio_index(r, args[1]);
    rate = args[2];
  }
  double value = webidl_number(r, rate).number;
  if (!isfinite(value) || fabs(value) > FLT_MAX) {
    dom_exception(r, "TypeError", "Expected a finite sample rate.");
  }
  spec.rate = (float)value;
  if (!spec.frames || spec.frames > UINT32_MAX / sizeof(float) || !spec.channels ||
      spec.channels > 32 || spec.rate < 3000 || spec.rate > 768000) {
    dom_exception(r, "NotSupportedError", "Unsupported audio format.");
  }
  return spec;
}

static ZxValue audio_buffer(ZxRuntime *r, ZxValue proto, AudioFormat spec,
                            ZxValue planes) {
  ZxValue data[] = {zx_number(spec.rate), zx_number(spec.frames),
                    zx_number(spec.frames / spec.rate), zx_number(spec.channels),
                    planes};
  ZxValue init[] = {zx_void(), host_state(r).heap->items[HOST_AUDIO_BUFFER_KEY],
                    zx_utf8(r, "AudioBuffer"), zx_array(r, data, 5), proto};
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), init, 5);
}

static ZxValue new_audio_buffer(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "Please use the 'new' operator.");
}

static ZxValue construct_audio_buffer(ZxRuntime *r, ZxValue ctor, ZxValue args) {
  AudioFormat spec = audio_format(r, args.heap->items, args.heap->length, 1);
  ZxValue proto = field(r, ctor, "prototype");
  return audio_buffer(r, proto, spec, audio_channels(r, spec.channels, spec.frames));
}

static ZxValue audio_buffer_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t count) {
  (void)fn;
  (void)count;
  int op = (int)args[0].number;
  ZxValue *call = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  ZxValue data = audio_buffer_data(r, call[0]);
  if (data.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  if (op < BUFFER_PLANES) {
    return data.heap->items[op];
  }
  ZxValue planes = data.heap->items[BUFFER_PLANES];
  int copy = op != BUFFER_PLANES;
  need_arguments(r, "AudioBuffer", buffer_names[op], n, copy ? 2 : 1);
  int kind = 0;
  size_t length = 0;
  if (copy) {
    zx_numeric_elements(call[1], &kind, &length);
    if (kind != ZX_TA_F32 || !zx_buffer_fixed_private(zx_view_storage(call[1]))) {
      dom_exception(r, "TypeError",
                    "Expected a Float32Array with a fixed, unshared buffer.");
    }
  }
  uint32_t index = audio_index(r, call[copy ? 2 : 1]);
  uint32_t start = copy && n >= 3 ? audio_index(r, call[3]) : 0;
  /* Argument conversion may detach either view. Acquire both spans after it. */
  void *other = copy ? (void *)zx_numeric_elements(call[1], &kind, &length) : NULL;
  if (copy && !length) {
    return zx_void();
  }
  if (index >= planes.heap->length) {
    dom_exception(r, "IndexSizeError", "Channel out of bounds.");
  }
  ZxValue plane = planes.heap->items[index];
  if (!copy) {
    return plane;
  }
  size_t frames = 0;
  unsigned char *bytes = (unsigned char *)zx_numeric_elements(plane, &kind, &frames);
  if (start < frames) {
    size_t samples = length < frames - start ? length : frames - start;
    bytes += start * sizeof(float);
    if (op == BUFFER_FROM) {
      memmove(other, bytes, samples * sizeof(float));
    } else {
      memmove(bytes, other, samples * sizeof(float));
    }
  }
  return zx_void();
}

static void audio_getter(ZxRuntime *r, ZxValue proto, const char *name, ZxNative entry,
                         int slot) {
  char title[48];
  snprintf(title, sizeof title, "get %s", name);
  ZxValue desc = zx_object(r, NULL, NULL, 0);
  put(r, desc, "get", receiver_function(r, entry, zx_number(slot), title, 0));
  put(r, desc, "enumerable", zx_boolean(1));
  put(r, desc, "configurable", zx_boolean(1));
  define_with(r, proto, zx_utf8(r, name), desc);
}

static ZxValue audio_buffer_interface(ZxRuntime *r, ZxValue fields) {
  ZxValue ctor = zx_native_closure(r, new_audio_buffer, NULL, 0);
  put(r, fields, "AudioBuffer", ctor);
  give_prototype(r, ctor, zx_utf8(r, "AudioBuffer"));
  define_with(r, ctor, zx_utf8(r, "length"), property_of(r, zx_number(1), 0, 0));
  ZxValue proto = field(r, ctor, "prototype");
  for (int i = 0; i < BUFFER_PLANES; i++) {
    audio_getter(r, proto, buffer_names[i], audio_buffer_member, i);
  }
  for (int i = BUFFER_PLANES; i <= BUFFER_TO; i++) {
    put(r, proto, buffer_names[i],
        receiver_function(r, audio_buffer_member, zx_number(i), buffer_names[i],
                          i == BUFFER_PLANES ? 1 : 2));
  }
  return proto;
}
