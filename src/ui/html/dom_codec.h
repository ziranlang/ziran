/* WebCodecs data objects own immutable snapshots. A clone shares the private
 * bytes but has independent lifetime and metadata. Only copyTo exposes bytes. */
enum {
  CODEC_AUDIO_CHUNK,
  CODEC_VIDEO_CHUNK,
  CODEC_COLOR,
  CODEC_AUDIO,
  CODEC_VIDEO,
  CODEC_COUNT
};

static const char *const codec_names[] = {"EncodedAudioChunk", "EncodedVideoChunk",
                                          "VideoColorSpace", "AudioData", "VideoFrame"};
static const int codec_keys[] = {HOST_ENCODED_AUDIO_KEY, HOST_ENCODED_VIDEO_KEY,
                                 HOST_VIDEO_COLOR_KEY, HOST_AUDIO_DATA_KEY,
                                 HOST_VIDEO_FRAME_KEY};

static ZxValue codec_ctor(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "Media data constructors require new");
}

static ZxValue codec_enum(ZxRuntime *r, ZxValue value, const char *options) {
  char name[64];
  value = zx_text(r, value);
  member_name(value, name);
  if (!*name || strchr(name, ' ') || !token_in(options, name)) {
    dom_exception(r, "TypeError", "Invalid media format or enum value");
  }
  return value;
}

static double codec_integer(ZxRuntime *r, ZxValue value, double low, double limit) {
  double number = trunc(webidl_number(r, value).number);
  if (!isfinite(number) || number < low || number >= limit) {
    dom_exception(r, "TypeError", "Media value out of range");
  }
  return number;
}

static ZxValue codec_time(ZxRuntime *r, ZxValue value, int duration) {
  if (duration && value.type == ZX_VOID) {
    return zx_null();
  }
  return zx_number(
      codec_integer(r, value, duration ? 0 : -0x1p63, duration ? 0x1p64 : 0x1p63));
}

/* Normalize a BufferSource to a byte view without losing its subrange. */
static ZxValue codec_view(ZxRuntime *r, ZxValue input, int shared) {
  ZxValue storage = zx_view_storage(input);
  int view = storage.type != ZX_VOID;
  if (!view) {
    storage = input;
  }
  if (!zx_buffer_attached(storage) || (!shared && !zx_buffer_fixed_private(storage))) {
    dom_exception(r, "TypeError", "Expected attached media storage");
  }
  ZxValue params[] = {zx_number(ZX_TA_U8), zx_number(ZX_TA_NEW), storage,
                      view ? field(r, input, "byteOffset") : zx_number(0),
                      field(r, input, "byteLength")};
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY), params, 5);
}

static unsigned char *codec_bytes(ZxRuntime *r, ZxValue view, size_t *size) {
  int kind = 0;
  unsigned char *data = (unsigned char *)zx_numeric_elements(view, &kind, size);
  if (kind != ZX_TA_U8 || (!data && *size) ||
      !zx_buffer_attached(zx_view_storage(view))) {
    dom_exception(r, "TypeError", "Invalid media byte view");
  }
  return data;
}

static ZxValue codec_snapshot(ZxRuntime *r, ZxValue view, size_t minimum,
                              ZxValue transfer) {
  validate_transfers(r, transfer);
  size_t size = 0;
  unsigned char *data = codec_bytes(r, view, &size);
  if (size < minimum) {
    dom_exception(r, "TypeError", "Insufficient media bytes");
  }
  ZxValue result = zx_numeric_array(r, ZX_TA_U8, data, minimum ? minimum : size);
  detach_transfers(transfer);
  return result;
}

static ZxValue codec_object(ZxRuntime *r, int kind, ZxValue state, ZxValue proto) {
  return webidl_instance(r, codec_keys[kind], codec_names[kind], state, proto);
}

static const char *const chunk_props[] = {"type", "timestamp", "duration",
                                          "byteLength"};

static ZxValue codec_chunk(ZxRuntime *r, int kind, ZxValue proto, ZxValue init) {
  ZxValue state = zx_array(r, NULL, 5);
  ZxRoots keep = {r->roots, &state, 1};
  r->roots = &keep;
  ZxValue *s = state.heap->items;
  s[4] = codec_view(r, field(r, init, "data"), 1);
  s[2] = codec_time(r, field(r, init, "duration"), 1);
  s[1] = codec_time(r, field(r, init, "timestamp"), 0);
  ZxValue transfer = kind == CODEC_AUDIO_CHUNK ? field(r, init, "transfer") : zx_void();
  s[0] = codec_enum(r, field(r, init, "type"), "key delta");
  s[4] = codec_snapshot(r, s[4], 0, transfer);
  s[3] = field(r, s[4], "byteLength");
  ZxValue result = codec_object(r, kind, state, proto);
  r->roots = keep.parent;
  return result;
}

static ZxValue chunk_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  int code = (int)args[0].number, op = code % 5;
  ZxValue *a = args[1].heap->items;
  ZxValue *s = webidl_state(r, a[0], codec_keys[code / 5]).heap->items;
  if (op < 4) {
    return s[op];
  }
  if (args[1].heap->length < 2) {
    dom_exception(r, "TypeError", "Missing destination");
  }
  ZxValue dest = codec_view(r, a[1], 1);
  size_t size, capacity;
  unsigned char *out = codec_bytes(r, dest, &capacity);
  unsigned char *in = codec_bytes(r, s[4], &size);
  if (size > capacity) {
    dom_exception(r, "TypeError", "Chunk destination too small");
  }
  if (size) {
    memcpy(out, in, size);
  }
  return zx_void();
}

static const char *const color_props[] = {"fullRange", "matrix", "primaries",
                                          "transfer"};

static ZxValue codec_color(ZxRuntime *r, ZxValue proto, ZxValue init) {
  const char *choices[] = {NULL, "rgb bt709 bt470bg smpte170m bt2020-ncl",
                           "bt709 bt470bg smpte170m bt2020 smpte432",
                           "bt709 smpte170m iec61966-2-1 linear pq hlg"};
  ZxValue state = zx_array(r, NULL, 4);
  ZxRoots keep = {r->roots, &state, 1};
  r->roots = &keep;
  for (int i = 0; i < 4; i++) {
    ZxValue v = webidl_object(init) ? field(r, init, color_props[i]) : zx_void();
    state.heap->items[i] = (v.type == ZX_VOID || v.type == ZX_NULL) ? zx_null()
                           : i ? codec_enum(r, v, choices[i])
                               : zx_boolean(zx_truth(v));
  }
  ZxValue result = codec_object(r, CODEC_COLOR, state, proto);
  r->roots = keep.parent;
  return result;
}

static ZxValue color_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  int op = (int)args[0].number;
  ZxValue *s =
      webidl_state(r, args[1].heap->items[0], HOST_VIDEO_COLOR_KEY).heap->items;
  if (op < 4) {
    return s[op];
  }
  ZxValue obj = zx_object(r, NULL, NULL, 0);
  for (int i = 0; i < 4; i++) {
    put(r, obj, color_props[i], s[i]);
  }
  return obj;
}

enum {
  PCM_FORMAT,
  PCM_RATE,
  PCM_CHANNELS,
  PCM_FRAMES,
  PCM_TIMESTAMP,
  PCM_DURATION,
  PCM_BYTES,
  PCM_PROTO,
  PCM_SIZE
};

static const char *const pcm_props[] = {"format",           "sampleRate",
                                        "numberOfChannels", "numberOfFrames",
                                        "timestamp",        "duration"};
static const char pcm_formats[] =
    "u8 s16 s32 f32 u8-planar s16-planar s32-planar f32-planar";

typedef struct {
  int planar, floating;
  size_t width;
} PcmLayout;

static PcmLayout pcm_layout(ZxValue format) {
  char name[64];
  member_name(format, name);
  return (PcmLayout){strchr(name, '-') != NULL, name[0] == 'f',
                     name[0] == 'u'   ? 1u
                     : name[1] == '1' ? 2u
                                      : 4u};
}

static ZxValue codec_audio(ZxRuntime *r, ZxValue proto, ZxValue init) {
  ZxValue state = zx_array(r, NULL, PCM_SIZE);
  ZxRoots keep = {r->roots, &state, 1};
  r->roots = &keep;
  ZxValue *s = state.heap->items;
  s[PCM_PROTO] = proto;
  s[PCM_BYTES] = codec_view(r, field(r, init, "data"), 0);
  s[PCM_FORMAT] = codec_enum(r, field(r, init, "format"), pcm_formats);
  PcmLayout layout = pcm_layout(s[PCM_FORMAT]);
  size_t channels =
      (size_t)codec_integer(r, field(r, init, "numberOfChannels"), 1, 0x1p32);
  size_t frames = (size_t)codec_integer(r, field(r, init, "numberOfFrames"), 1, 0x1p32);
  double rate = webidl_number(r, field(r, init, "sampleRate")).number;
  if (!isfinite(rate) || fabs(rate) > FLT_MAX) {
    dom_exception(r, "TypeError", "Invalid sample rate");
  }
  rate = trunc((float)rate);
  s[PCM_TIMESTAMP] = codec_time(r, field(r, init, "timestamp"), 0);
  ZxValue transfer = field(r, init, "transfer");
  if (channels > 32 || rate < 3000 || rate > 768000) {
    dom_exception(r, "NotSupportedError", "Unsupported audio configuration");
  }
  if (frames > UINT32_MAX / (channels * layout.width)) {
    dom_exception(r, "TypeError", "Audio data too large");
  }
  s[PCM_CHANNELS] = zx_number((double)channels);
  s[PCM_FRAMES] = zx_number((double)frames);
  s[PCM_RATE] = zx_number(rate);
  s[PCM_DURATION] = zx_number(trunc((double)frames * 1000000.0 / rate));
  s[PCM_BYTES] =
      codec_snapshot(r, s[PCM_BYTES], frames * channels * layout.width, transfer);
  ZxValue result = codec_object(r, CODEC_AUDIO, state, proto);
  r->roots = keep.parent;
  return result;
}

/* PCM spans can start at unaligned byte offsets. The positive and negative
 * endpoints of each signed format both map exactly to unit magnitude. */
static float pcm_read(const unsigned char *p, PcmLayout layout) {
  if (layout.floating) {
    float f;
    memcpy(&f, p, sizeof f);
    return f;
  }
  int32_t sample;
  if (layout.width == 1) {
    sample = (int)*p - 128;
  } else if (layout.width == 2) {
    int16_t v;
    memcpy(&v, p, sizeof v);
    sample = v;
  } else {
    memcpy(&sample, p, sizeof sample);
  }
  float half = layout.width == 1   ? 128.0f
               : layout.width == 2 ? 32768.0f
                                   : 2147483648.0f;
  return (float)sample / (sample < 0 ? half : half - 1);
}

static void pcm_write(unsigned char *p, PcmLayout layout, float sample) {
  if (layout.floating) {
    memcpy(p, &sample, sizeof sample);
    return;
  }
  if (isnan(sample)) {
    sample = 0;
  }
  sample = fmaxf(-1, fminf(sample, 1));
  if (layout.width == 1) {
    *p = (unsigned char)(128 + sample * (sample < 0 ? 128 : 127));
  } else if (layout.width == 2) {
    int16_t v = (int16_t)(sample * (sample < 0 ? 32768 : 32767));
    memcpy(p, &v, sizeof v);
  } else {
    int32_t v = sample >= 1 ? INT32_MAX : (int32_t)(sample * 2147483648.0f);
    memcpy(p, &v, sizeof v);
  }
}

static ZxValue pcm_copy(ZxRuntime *r, ZxValue *s, ZxValue options, ZxValue destination,
                        int copy) {
  if (!webidl_object(options)) {
    dom_exception(r, "TypeError", "Missing audio copy options");
  }
  ZxValue value = field(r, options, "format");
  ZxValue format =
      value.type == ZX_VOID ? s[PCM_FORMAT] : codec_enum(r, value, pcm_formats);
  ZxValue count = field(r, options, "frameCount");
  size_t frames = count.type == ZX_VOID ? 0 : webidl_uint32(r, count);
  size_t offset = webidl_uint32(r, field(r, options, "frameOffset"));
  ZxValue index = field(r, options, "planeIndex");
  if (index.type == ZX_VOID) {
    dom_exception(r, "TypeError", "Missing plane index");
  }
  size_t plane = webidl_uint32(r, index);
  ZxValue dest = copy ? codec_view(r, destination, 1) : zx_void();
  if (s[PCM_BYTES].type == ZX_VOID) {
    dom_exception(r, "InvalidStateError", "AudioData is closed");
  }
  PcmLayout in = pcm_layout(s[PCM_FORMAT]), out = pcm_layout(format);
  size_t channels = (size_t)s[PCM_CHANNELS].number,
         total = (size_t)s[PCM_FRAMES].number;
  if (plane >= (out.planar ? channels : 1) || offset >= total ||
      frames > total - offset) {
    dom_exception(r, "RangeError", "Invalid audio plane or frame range");
  }
  if (count.type == ZX_VOID) {
    frames = total - offset;
  }
  size_t stride = out.planar ? 1 : channels;
  if (frames > UINT32_MAX / (stride * out.width)) {
    dom_exception(r, "RangeError", "Audio allocation too large");
  }
  size_t bytes = frames * stride * out.width;
  if (!copy) {
    return zx_number((double)bytes);
  }
  size_t capacity, size;
  unsigned char *target = codec_bytes(r, dest, &capacity);
  const unsigned char *source = codec_bytes(r, s[PCM_BYTES], &size);
  if (capacity < bytes) {
    dom_exception(r, "RangeError", "Audio destination too small");
  }
  for (size_t i = 0; i < frames; i++) {
    for (size_t j = 0; j < stride; j++) {
      size_t channel = out.planar ? plane : j;
      size_t at =
          in.planar ? channel * total + i + offset : (i + offset) * channels + channel;
      const unsigned char *src = source + at * in.width;
      unsigned char *dst = target + (i * stride + j) * out.width;
      if (in.width == out.width && in.floating == out.floating) {
        memcpy(dst, src, in.width);
      } else {
        pcm_write(dst, out, pcm_read(src, in));
      }
    }
  }
  return zx_void();
}

static ZxValue pcm_member(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items;
  ZxValue *s = webidl_state(r, a[0], HOST_AUDIO_DATA_KEY).heap->items;
  if (args[0].type == ZX_NUMBER) {
    return s[(int)args[0].number];
  }
  char op[64];
  member_name(args[0], op);
  if (!strcmp(op, "close")) {
    s[PCM_BYTES] = zx_void();
    s[PCM_FORMAT] = zx_null();
    s[PCM_RATE] = s[PCM_CHANNELS] = s[PCM_FRAMES] = s[PCM_DURATION] = zx_number(0);
    return zx_void();
  }
  if (s[PCM_BYTES].type == ZX_VOID) {
    dom_exception(r, "InvalidStateError", "AudioData is closed");
  }
  if (!strcmp(op, "clone")) {
    return codec_object(r, CODEC_AUDIO, zx_array(r, s, PCM_SIZE), s[PCM_PROTO]);
  }
  int copy = !strcmp(op, "copyTo");
  need_arguments(r, "AudioData", op, args[1].heap->length - 1, copy ? 2 : 1);
  return pcm_copy(r, s, a[copy ? 2 : 1], a[1], copy);
}

#include "dom_video_frame.h"

static ZxValue construct_codec(ZxRuntime *r, ZxValue ctor, ZxValue args) {
  int kind = (int)ctor.heap->items[0].number;
  if (kind == CODEC_VIDEO) {
    return construct_vf(r, ctor, args);
  }
  ZxValue init = args.heap->length ? args.heap->items[0] : zx_void();
  ZxValue proto = field(r, ctor, "prototype");
  if (!webidl_object(init) &&
      !(kind == CODEC_COLOR && (init.type == ZX_NULL || init.type == ZX_VOID))) {
    dom_exception(r, "TypeError", "Invalid media data initializer");
  }
  if (kind == CODEC_COLOR) {
    return codec_color(r, proto, init);
  }
  if (kind == CODEC_AUDIO) {
    return codec_audio(r, proto, init);
  }
  return codec_chunk(r, kind, proto, init);
}

static void codec_globals(ZxRuntime *r, Node *doc, ZxValue fields) {
  for (int kind = 0; kind < CODEC_COUNT; kind++) {
    ZxValue tag[] = {zx_number(kind), doc->self,
                     kind == CODEC_VIDEO
                         ? field(r, field(r, fields, "VideoColorSpace"), "prototype")
                         : zx_void()};
    ZxValue ctor = zx_native_closure(r, codec_ctor, tag, kind == CODEC_VIDEO ? 3 : 1);
    put(r, fields, codec_names[kind], ctor);
    give_prototype(r, ctor, zx_utf8(r, codec_names[kind]));
    define_with(r, ctor, zx_utf8(r, "length"),
                property_of(r, zx_number(kind != CODEC_COLOR), 0, 0));
    ZxValue proto = field(r, ctor, "prototype");
    if (kind == CODEC_VIDEO) {
      vf_members(r, proto);
    } else if (kind == CODEC_AUDIO) {
      for (int i = 0; i < PCM_BYTES; i++) {
        webidl_getter(r, proto, pcm_props[i], pcm_member, i);
      }
      const char *methods[] = {"close", "clone", "allocationSize", "copyTo"};
      for (int i = 0; i < 4; i++) {
        om_method(r, proto, methods[i], pcm_member, zx_utf8(r, methods[i]),
                  i < 2 ? 0 : i - 1);
      }
    } else if (kind == CODEC_COLOR) {
      for (int i = 0; i < 4; i++) {
        webidl_getter(r, proto, color_props[i], color_member, i);
      }
      om_method(r, proto, "toJSON", color_member, zx_number(4), 0);
    } else {
      for (int i = 0; i < 4; i++) {
        webidl_getter(r, proto, chunk_props[i], chunk_member, 5 * kind + i);
      }
      om_method(r, proto, "copyTo", chunk_member, zx_number(5 * kind + 4), 1);
    }
  }
}
