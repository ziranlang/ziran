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
    spec.frames = webidl_uint32(r, length);
    ZxValue channels = field(r, args[0], "numberOfChannels");
    spec.channels = channels.type == ZX_VOID ? 1 : webidl_uint32(r, channels);
    rate = field(r, args[0], "sampleRate");
  } else {
    if (count < 3) {
      dom_exception(r, "TypeError", "Expected channels, length and sample rate.");
    }
    spec.channels = webidl_uint32(r, args[0]);
    spec.frames = webidl_uint32(r, args[1]);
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
  uint32_t index = webidl_uint32(r, call[copy ? 2 : 1]);
  uint32_t start = copy && n >= 3 ? webidl_uint32(r, call[3]) : 0;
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

static ZxValue audio_buffer_interface(ZxRuntime *r, ZxValue fields) {
  ZxValue ctor = zx_native_closure(r, new_audio_buffer, NULL, 0);
  put(r, fields, "AudioBuffer", ctor);
  give_prototype(r, ctor, zx_utf8(r, "AudioBuffer"));
  define_with(r, ctor, zx_utf8(r, "length"), property_of(r, zx_number(1), 0, 0));
  ZxValue proto = field(r, ctor, "prototype");
  for (int i = 0; i < BUFFER_PLANES; i++) {
    webidl_getter(r, proto, buffer_names[i], audio_buffer_member, i);
  }
  for (int i = BUFFER_PLANES; i <= BUFFER_TO; i++) {
    put(r, proto, buffer_names[i],
        receiver_function(r, audio_buffer_member, zx_number(i), buffer_names[i],
                          i == BUFFER_PLANES ? 1 : 2));
  }
  return proto;
}

/* Read little-endian PCM or IEEE float WAVE data from the transferred bytes.
 * Do not keep a borrowed view across allocations or a JS callback. */
static unsigned audio_le16(const unsigned char *p) {
  return p[0] | (unsigned)p[1] << 8;
}

static uint32_t audio_le32(const unsigned char *p) {
  return audio_le16(p) | (uint32_t)audio_le16(p + 2) << 16;
}

static double audio_pcm(const unsigned char *p, int format, int width) {
  if (format == 3) {
    uint32_t bits = audio_le32(p);
    float sample;
    memcpy(&sample, &bits, 4);
    return isfinite(sample) ? sample : 0;
  }
  if (width == 1) {
    return (p[0] - 128) / 128.;
  }
  uint32_t bits = 0;
  for (int i = 0; i < width; i++) {
    bits |= (uint32_t)p[i] << (8 * i);
  }
  return (int32_t)(bits << (8 * (4 - width))) / 2147483648.;
}

static ZxValue audio_decode_wave(ZxRuntime *r, OfflineContext *ctx, ZxValue bytes) {
  int kind = 0;
  size_t size = 0;
  const unsigned char *p = zx_numeric_elements(bytes, &kind, &size);
  if (size < 12 || memcmp(p, "RIFF", 4) || memcmp(p + 8, "WAVE", 4)) {
    return zx_void();
  }
  size_t samples = 0, length = 0;
  unsigned format = 0, channels = 0, rate = 0, stride = 0, bits = 0;
  for (size_t i = 12; i <= size - 8;) {
    size_t n = audio_le32(p + i + 4);
    if (n > size - i - 8) {
      return zx_void();
    }
    if (!memcmp(p + i, "fmt ", 4) && n >= 16) {
      format = audio_le16(p + i + 8);
      channels = audio_le16(p + i + 10);
      rate = audio_le32(p + i + 12);
      stride = audio_le16(p + i + 20);
      bits = audio_le16(p + i + 22);
    }
    if (!memcmp(p + i, "data", 4)) {
      samples = i + 8;
      length = n;
    }
    i += 8 + n + (n & 1);
  }
  if (!channels || channels > 32 || rate < 3000 || rate > 768000 || !bits ||
      bits > 32 || bits % 8 || stride != channels * (bits / 8) ||
      !(format == 1 || (format == 3 && bits == 32)) || length < stride) {
    return zx_void();
  }
  size_t frames = length / stride;
  double total = ceil(frames * ctx->rate / rate);
  if (total > UINT32_MAX / sizeof(float) / channels) {
    return zx_void();
  }
  AudioFormat spec = {channels, (uint32_t)total, ctx->rate};
  ZxValue planes = audio_channels(r, channels, spec.frames);
  ZxRoots roots = {r->roots, &planes, 1};
  r->roots = &roots;
  p = zx_numeric_elements(bytes, &kind, &size);
  for (unsigned c = 0; c < channels; c++) {
    size_t count;
    float *dest = (float *)zx_numeric_elements(planes.heap->items[c], &kind, &count);
    for (size_t j = 0; j < count; j++) {
      double x = j * (double)rate / ctx->rate;
      size_t frame = (size_t)x;
      if (frame >= frames) {
        frame = frames - 1;
      }
      const unsigned char *pos = p + samples + frame * stride + c * (bits / 8);
      double a = audio_pcm(pos, format, bits / 8),
             b = frame + 1 < frames ? audio_pcm(pos + stride, format, bits / 8) : a;
      dest[j] = a + (b - a) * (x - frame);
    }
  }
  ZxValue result = audio_buffer(r, ctx->buffer_proto, spec, planes);
  r->roots = roots.parent;
  return result;
}

static ZxValue audio_decode(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  OfflineContext *ctx = audio_context_data(r, a[0]);
  if (!ctx || !n || !zx_buffer_transferable(a[1])) {
    return zx_promise_reject(
        r, zx_promise_new(r),
        dom_error(r, "TypeError", "Expected an attached ArrayBuffer"));
  }
  ZxValue live[] = {zx_buffer_copy(r, a[1]), zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  zx_buffer_detach(a[1]);
  ZxValue init[] = {zx_number(ZX_TA_U8), zx_number(ZX_TA_NEW), live[0]};
  live[0] = zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY), init, 3);
  live[1] = audio_decode_wave(r, ctx, live[0]);
  int ok = live[1].type != ZX_VOID;
  if (!ok) {
    live[1] = dom_error(r, "EncodingError", "Cannot decode audio data");
  }
  live[2] = zx_promise_new(r);
  size_t callback = ok ? 2 : 3;
  if (n >= callback && a[callback].type == ZX_FUNCTION) {
    queue_task(r, a[callback], zx_array(r, &live[1], 1), 0, 0, 0);
  }
  ZxValue result = ok ? zx_promise_resolve(r, live[2], live[1])
                      : zx_promise_reject(r, live[2], live[1]);
  r->roots = roots.parent;
  return result;
}
