/* The codecs of media: Opus through libopus, VP8 and VP9 through libvpx. Both are
 * opened when a page first needs one, and without them the page hears that the codec is
 * not supported. library/codecs.js has the WebCodecs classes. */
enum { OPUS_CODER, OPUS_READER, VPX_CODER, VPX_READER };

static const char *const media_codecs[] = {"opus encoder", "opus decoder",
                                           "vpx encoder", "vpx decoder"};

/* What of libvpx's structures this file uses, as of its encoder interface 36 and its
 * decoder interface 12. The library refuses a program that expects another one. */
enum {
  VPX_ENCODER_ABI = 36,
  VPX_DECODER_ABI = 12,
  VPX_I420 = 0x102,
  VPX_KEY = 1,
  VPX_REALTIME = 1,
  VPX_CONSTANT_RATE = 1,
  VPX_SET_SPEED = 13
};

typedef struct {
  int format, color, range;
  unsigned width, height, depth, shown_width, shown_height, render_width, render_height,
      half_x, half_y;
  unsigned char *planes[4];
  int strides[4];
} VpxImage;

typedef struct {
  unsigned usage, threads, profile, width, height;
  int depth;
  unsigned input_depth;
  int time_numerator, time_denominator;
  uint32_t resilient;
  int pass;
  unsigned lag, drop, resize, scaled_width, scaled_height, resize_up, resize_down;
  int rate_control;

  struct {
    void *data;
    size_t size;
  } statistics[2];

  unsigned bitrate, least_quantizer, most_quantizer, undershoot, overshoot, buffer,
      buffer_start, buffer_best, bias, least_section, most_section, complexity;
  int key_mode;
  unsigned key_least, key_most;
} VpxConfig;

typedef struct {
  int kind;

  union {
    struct {
      void *data;
      size_t size;
      int64_t time;
      unsigned long duration;
      uint32_t flags;
    } frame;

    char all[248];
  } data;
} VpxPacket;

typedef struct {
  void *library;
  void *(*vp8_encoder)(void), *(*vp9_encoder)(void), *(*vp8_decoder)(void),
      *(*vp9_decoder)(void);
  int (*defaults)(void *, void *, unsigned);
  int (*open_encoder)(void *, void *, const void *, long, int);
  int (*open_decoder)(void *, void *, const void *, long, int);
  int (*encode)(void *, const void *, int64_t, unsigned long, long, unsigned long);
  const VpxPacket *(*packet)(void *, const void **);
  int (*decode)(void *, const unsigned char *, unsigned, void *, long);
  const VpxImage *(*image)(void *, const void **);
  void *(*wrap)(void *, int, unsigned, unsigned, unsigned, unsigned char *);
  int (*control)(void *, int, ...);
  int (*close)(void *);
} Vpx;

typedef struct {
  void *library;
  void *(*open_encoder)(int32_t, int, int, int *);
  int (*tell_encoder)(void *, int, ...);
  int32_t (*encode)(void *, const float *, int, unsigned char *, int32_t);
  void (*close_encoder)(void *);
  void *(*open_decoder)(int32_t, int, int *);
  int (*decode)(void *, const unsigned char *, int32_t, float *, int, int);
  void (*close_decoder)(void *);
} OpusLibrary;

typedef struct {
  const char *name;
  size_t place;
} CodecSymbol;

/* Fills TABLE, whose first member is the library, or leaves that empty. */
static int open_codec_library(void *table, const char *name, const CodecSymbol *symbols,
                              size_t count) {
  void **library = table;
  if (*library) {
    return 1;
  }
  void *opened = dlopen(name, RTLD_NOW | RTLD_LOCAL);
  for (size_t i = 0; opened && i < count; i++) {
    void *found = dlsym(opened, symbols[i].name);
    if (!found) {
      dlclose(opened);
      return 0;
    }
    memcpy((char *)table + symbols[i].place, &found, sizeof found);
  }
  *library = opened;
  return opened != NULL;
}

static const Vpx *vpx_library(void) {
  static Vpx vpx;
  static const CodecSymbol symbols[] = {
      {"vpx_codec_vp8_cx", offsetof(Vpx, vp8_encoder)},
      {"vpx_codec_vp9_cx", offsetof(Vpx, vp9_encoder)},
      {"vpx_codec_vp8_dx", offsetof(Vpx, vp8_decoder)},
      {"vpx_codec_vp9_dx", offsetof(Vpx, vp9_decoder)},
      {"vpx_codec_enc_config_default", offsetof(Vpx, defaults)},
      {"vpx_codec_enc_init_ver", offsetof(Vpx, open_encoder)},
      {"vpx_codec_dec_init_ver", offsetof(Vpx, open_decoder)},
      {"vpx_codec_encode", offsetof(Vpx, encode)},
      {"vpx_codec_get_cx_data", offsetof(Vpx, packet)},
      {"vpx_codec_decode", offsetof(Vpx, decode)},
      {"vpx_codec_get_frame", offsetof(Vpx, image)},
      {"vpx_img_wrap", offsetof(Vpx, wrap)},
      {"vpx_codec_control_", offsetof(Vpx, control)},
      {"vpx_codec_destroy", offsetof(Vpx, close)}};
  return open_codec_library(&vpx, "libvpx.so.9", symbols,
                            sizeof symbols / sizeof *symbols)
             ? &vpx
             : NULL;
}

static const OpusLibrary *opus_library(void) {
  static OpusLibrary opus;
  static const CodecSymbol symbols[] = {
      {"opus_encoder_create", offsetof(OpusLibrary, open_encoder)},
      {"opus_encoder_ctl", offsetof(OpusLibrary, tell_encoder)},
      {"opus_encode_float", offsetof(OpusLibrary, encode)},
      {"opus_encoder_destroy", offsetof(OpusLibrary, close_encoder)},
      {"opus_decoder_create", offsetof(OpusLibrary, open_decoder)},
      {"opus_decode_float", offsetof(OpusLibrary, decode)},
      {"opus_decoder_destroy", offsetof(OpusLibrary, close_decoder)}};
  return open_codec_library(&opus, "libopus.so.0", symbols,
                            sizeof symbols / sizeof *symbols)
             ? &opus
             : NULL;
}

typedef struct {
  int kind, channels, open;
  unsigned width, height;
  int64_t time;
  void *opus;
  uint64_t vpx[64];     /* vpx_codec_ctx_t */
  uint64_t image[64];   /* vpx_image_t */
  uint64_t config[256]; /* vpx_codec_enc_cfg_t */
  unsigned char *planes;
} MediaCodec;

static void free_media_codec(void *pointer) {
  MediaCodec *codec = pointer;
  if (codec->open && codec->kind == OPUS_CODER) {
    opus_library()->close_encoder(codec->opus);
  } else if (codec->open && codec->kind == OPUS_READER) {
    opus_library()->close_decoder(codec->opus);
  } else if (codec->open) {
    vpx_library()->close(codec->vpx);
  }
  free(codec->planes);
  free(codec);
}

static const ZxClass media_codec_class = {"MediaCodec", free_media_codec, NULL};

static double codec_option(ZxRuntime *r, ZxValue options, const char *name,
                           double fallback) {
  ZxValue value = field(r, options, name);
  return value.type == ZX_NUMBER ? value.number : fallback;
}

static int open_opus_encoder(ZxRuntime *r, MediaCodec *codec, ZxValue options) {
  /* The numbers are those of opus_defines.h. */
  enum {
    APPLICATION = 2049,
    BITRATE = 4002,
    VBR = 4006,
    COMPLEXITY = 4010,
    FEC = 4012,
    LOSS = 4014,
    DTX = 4016
  };

  int error = 0;
  codec->opus = opus_library()->open_encoder(
      (int32_t)codec_option(r, options, "sampleRate", 48000), codec->channels,
      (int)codec_option(r, options, "application", APPLICATION), &error);
  if (!codec->opus) {
    return 0;
  }

  static const struct {
    const char *name;
    int request;
  } settings[] = {{"bitrate", BITRATE}, {"variable", VBR}, {"complexity", COMPLEXITY},
                  {"fec", FEC},         {"loss", LOSS},    {"dtx", DTX}};

  for (size_t i = 0; i < sizeof settings / sizeof *settings; i++) {
    double value = codec_option(r, options, settings[i].name, -1);
    if (value >= 0) {
      opus_library()->tell_encoder(codec->opus, settings[i].request, (int32_t)value);
    }
  }
  return 1;
}

static int open_vpx(ZxRuntime *r, MediaCodec *codec, ZxValue options) {
  const Vpx *vpx = vpx_library();
  int nine = zx_truth(field(r, options, "vp9"));
  if (codec->kind == VPX_READER) {
    return !vpx->open_decoder(codec->vpx,
                              nine ? vpx->vp9_decoder() : vpx->vp8_decoder(), NULL, 0,
                              VPX_DECODER_ABI);
  }
  void *encoder = nine ? vpx->vp9_encoder() : vpx->vp8_encoder();
  VpxConfig *config = (VpxConfig *)codec->config;
  if (vpx->defaults(encoder, config, 0)) {
    return 0;
  }
  codec->width = config->width = (unsigned)codec_option(r, options, "width", 0);
  codec->height = config->height = (unsigned)codec_option(r, options, "height", 0);
  config->time_numerator = 1;
  config->time_denominator = 1000000;
  config->lag = 0;
  config->resilient = 1;
  config->key_mode = 0; /* The caller says which frames are key frames. */
  config->bitrate = (unsigned)fmax(1, codec_option(r, options, "bitrate", 0) / 1000);
  if (zx_truth(field(r, options, "constant"))) {
    config->rate_control = VPX_CONSTANT_RATE;
  }
  if (vpx->open_encoder(codec->vpx, encoder, config, 0, VPX_ENCODER_ABI)) {
    return 0;
  }
  codec->open = 1;
  vpx->control(codec->vpx, VPX_SET_SPEED, 8);
  size_t luma = (size_t)codec->width * codec->height,
         chroma = (size_t)((codec->width + 1) / 2) * ((codec->height + 1) / 2);
  codec->planes = malloc(luma + 2 * chroma);
  if (!codec->planes) {
    zx_error("out of memory");
  }
  return vpx->wrap(codec->image, VPX_I420, codec->width, codec->height, 1,
                   codec->planes) != NULL;
}

/* codec(name, options): an open codec, or nothing when this computer cannot. */
static ZxValue open_media_codec(ZxRuntime *r, const ZxValue *args) {
  char name[64];
  member_name(args[0], name);
  int kind = 0;
  while (kind < VPX_READER && strcmp(media_codecs[kind], name)) {
    kind++;
  }
  if (kind < VPX_CODER ? !opus_library() : !vpx_library()) {
    return zx_void();
  }
  MediaCodec *codec = calloc(1, sizeof *codec);
  if (!codec) {
    zx_error("out of memory");
  }
  codec->kind = kind;
  codec->channels = (int)codec_option(r, args[1], "numberOfChannels", 1);
  ZxValue handle = zx_userdata(r, &media_codec_class, codec, zx_void());
  int error = 0;
  if (kind == OPUS_CODER) {
    codec->open = open_opus_encoder(r, codec, args[1]);
  } else if (kind == OPUS_READER) {
    codec->opus = opus_library()->open_decoder(48000, codec->channels, &error);
    codec->open = codec->opus != NULL;
  } else {
    codec->open = open_vpx(r, codec, args[1]);
  }
  return codec->open ? handle : zx_void();
}

/* The weights of red and blue in the brightness of a pixel. */
typedef struct {
  double red, blue;
  int full;
} YuvMatrix;

static YuvMatrix yuv_matrix(ZxRuntime *r, ZxValue color) {
  YuvMatrix result = {0.299, 0.114, zx_truth(field(r, color, "fullRange"))};
  char name[64] = "";
  ZxValue matrix = field(r, color, "matrix");
  if (matrix.type == ZX_STRING) {
    member_name(matrix, name);
  }
  if (!strcmp(name, "bt709") || !strcmp(name, "rgb")) {
    result = (YuvMatrix){0.2126, 0.0722, result.full};
  } else if (!strcmp(name, "bt2020-ncl")) {
    result = (YuvMatrix){0.2627, 0.0593, result.full};
  }
  return result;
}

static unsigned char yuv_byte(double value) {
  return (unsigned char)fmax(0, fmin(255, value + 0.5));
}

/* Writes the RGBA pixels as I420. */
static void rgba_to_yuv(const unsigned char *pixels, const VpxImage *image,
                        YuvMatrix m) {
  double luma = m.full ? 1 : 219.0 / 255, chroma = m.full ? 1 : 224.0 / 255,
         base = m.full ? 0 : 16;
  unsigned w = image->shown_width, h = image->shown_height;
  for (unsigned y = 0; y < h; y++) {
    for (unsigned x = 0; x < w; x++) {
      const unsigned char *p = pixels + 4 * ((size_t)y * w + x);
      image->planes[0][(size_t)y * (size_t)image->strides[0] + x] = yuv_byte(
          base + luma * (m.red * p[0] + (1 - m.red - m.blue) * p[1] + m.blue * p[2]));
    }
  }
  for (unsigned y = 0; y < (h + 1) / 2; y++) {
    for (unsigned x = 0; x < (w + 1) / 2; x++) {
      double rgb[3] = {0};
      for (unsigned k = 0; k < 4; k++) {
        unsigned sx = 2 * x + (k & 1), sy = 2 * y + (k >> 1);
        const unsigned char *p =
            pixels + 4 * ((size_t)(sy < h ? sy : h - 1) * w + (sx < w ? sx : w - 1));
        for (int c = 0; c < 3; c++) {
          rgb[c] += p[c] / 4.0;
        }
      }
      double bright = m.red * rgb[0] + (1 - m.red - m.blue) * rgb[1] + m.blue * rgb[2];
      image->planes[1][(size_t)y * (size_t)image->strides[1] + x] =
          yuv_byte(128 + chroma * (rgb[2] - bright) / (2 * (1 - m.blue)));
      image->planes[2][(size_t)y * (size_t)image->strides[2] + x] =
          yuv_byte(128 + chroma * (rgb[0] - bright) / (2 * (1 - m.red)));
    }
  }
}

static void yuv_to_rgba(const VpxImage *image, unsigned char *out, YuvMatrix m) {
  double luma = m.full ? 1 : 255.0 / 219, chroma = m.full ? 1 : 255.0 / 224,
         base = m.full ? 0 : 16;
  for (unsigned y = 0; y < image->shown_height; y++) {
    for (unsigned x = 0; x < image->shown_width; x++, out += 4) {
      size_t half = y >> image->half_y;
      double bright =
          luma * (image->planes[0][(size_t)y * (size_t)image->strides[0] + x] - base);
      double u = chroma * (image->planes[1][half * (size_t)image->strides[1] +
                                            (x >> image->half_x)] -
                           128),
             v = chroma * (image->planes[2][half * (size_t)image->strides[2] +
                                            (x >> image->half_x)] -
                           128);
      double red = bright + 2 * (1 - m.red) * v, blue = bright + 2 * (1 - m.blue) * u;
      out[0] = yuv_byte(red);
      out[1] = yuv_byte((bright - m.red * red - m.blue * blue) / (1 - m.red - m.blue));
      out[2] = yuv_byte(blue);
      out[3] = 255;
    }
  }
}

/* frame(codec, pixels, duration, flags, color): [bytes, is key], or an error's text. */
static ZxValue encode_picture(ZxRuntime *r, MediaCodec *codec, const ZxValue *args) {
  const Vpx *vpx = vpx_library();
  size_t size;
  const unsigned char *pixels = codec_bytes(r, args[0], &size);
  if (size < (size_t)codec->width * codec->height * 4) {
    zx_error("too few pixels for the encoder");
  }
  rgba_to_yuv(pixels, (const VpxImage *)codec->image, yuv_matrix(r, args[3]));
  unsigned long duration = (unsigned long)fmax(1, args[1].number);
  int failed = vpx->encode(codec->vpx, codec->image, codec->time, duration,
                           (long)args[2].number, VPX_REALTIME);
  codec->time += (int64_t)duration;
  if (failed) {
    return zx_utf8(r, "The frame cannot be encoded.");
  }
  const void *place = NULL;
  for (const VpxPacket *packet; (packet = vpx->packet(codec->vpx, &place));) {
    if (!packet->kind) {
      ZxValue result[] = {zx_numeric_array(r, ZX_TA_U8, packet->data.frame.data,
                                           packet->data.frame.size),
                          zx_boolean(packet->data.frame.flags & VPX_KEY)};
      return zx_array(r, result, 2);
    }
  }
  return zx_void();
}

/* frame(codec, bytes, color): [width, height, pixels], or an error's text. */
static ZxValue decode_picture(ZxRuntime *r, MediaCodec *codec, const ZxValue *args) {
  const Vpx *vpx = vpx_library();
  size_t size;
  const unsigned char *bytes = codec_bytes(r, args[0], &size);
  if (!size || vpx->decode(codec->vpx, bytes, (unsigned)size, NULL, 0)) {
    return zx_utf8(r, "The data is not a frame of this codec.");
  }
  const void *place = NULL;
  const VpxImage *image = vpx->image(codec->vpx, &place);
  if (!image) {
    return zx_void();
  }
  if (image->format & 0x800) {
    return zx_utf8(r, "Pictures with more than 8 bits are not supported.");
  }
  size = (size_t)image->shown_width * image->shown_height * 4;
  unsigned char *pixels = malloc(size);
  if (!pixels) {
    zx_error("out of memory");
  }
  yuv_to_rgba(image, pixels, yuv_matrix(r, args[1]));
  ZxValue result[] = {zx_number(image->shown_width), zx_number(image->shown_height),
                      zx_numeric_array(r, ZX_TA_U8, pixels, size)};
  free(pixels);
  return zx_array(r, result, 3);
}

/* Runs an open codec on one frame. Sound is interleaved floats. */
static ZxValue run_media_codec(ZxRuntime *r, const ZxValue *args) {
  MediaCodec *codec = zx_userdata_data(args[0], &media_codec_class);
  if (codec->kind == VPX_CODER) {
    return encode_picture(r, codec, args + 1);
  }
  if (codec->kind == VPX_READER) {
    return decode_picture(r, codec, args + 1);
  }
  int kind;
  size_t length;
  const void *data = zx_numeric_elements(args[1], &kind, &length);
  if (codec->kind == OPUS_CODER) {
    unsigned char packet[4000];
    int32_t size = opus_library()->encode(codec->opus, data,
                                          (int)(length / (size_t)codec->channels),
                                          packet, sizeof packet);
    return size < 0 ? zx_utf8(r, "The sound cannot be encoded.")
                    : zx_numeric_array(r, ZX_TA_U8, packet, (size_t)size);
  }

  enum { MOST = 5760 }; /* 120 ms */

  float *sound = malloc(sizeof(float) * MOST * (size_t)codec->channels);
  if (!sound) {
    zx_error("out of memory");
  }
  int frames =
      opus_library()->decode(codec->opus, data, (int32_t)length, sound, MOST, 0);
  ZxValue result = frames < 0
                       ? zx_utf8(r, "The data is not a packet of this codec.")
                       : zx_numeric_array(r, ZX_TA_F32, sound,
                                          (size_t)frames * (size_t)codec->channels);
  free(sound);
  return result;
}

/* pixels(source, width, height): what a VideoFrame or a canvas shows, scaled, as RGBA.
 */
static ZxValue source_pixels(ZxRuntime *r, const ZxValue *args) {
  ZxValue keys[] = {args[0], host_state(r).heap->items[HOST_VIDEO_FRAME_KEY]};
  ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2);
  ZxValue bytes = zx_void();
  double x = 0, y = 0, w = 0, h = 0;
  size_t stride = 0;
  int swap = 0;
  if (state.type == ZX_ARRAY && state.heap->items[VF_BYTES].type != ZX_VOID) {
    ZxValue *s = state.heap->items, *visible = rect_state(r, s[VF_VISIBLE], 0);
    bytes = s[VF_BYTES];
    x = visible[0].number;
    y = visible[1].number;
    w = visible[2].number;
    h = visible[3].number;
    stride = (size_t)s[VF_STRIDE].number;
    swap = s[VF_FORMAT].heap->text[0] == 'B';
  } else if (state.type != ZX_ARRAY) {
    Canvas *canvas = canvas_source(r, args[0]);
    if (canvas && canvas->surface && canvas->width && canvas->height) {
      w = canvas->width;
      h = canvas->height;
      stride = (size_t)canvas->width * 4;
      bytes = codec_view(r,
                         field(r,
                               canvas_read_pixels(r, canvas, 0, 0, canvas->width,
                                                  canvas->height, zx_void()),
                               "data"),
                         1);
    }
  }
  if (bytes.type == ZX_VOID) {
    return zx_void();
  }
  size_t size, width = (size_t)args[1].number, height = (size_t)args[2].number;
  const unsigned char *from = codec_bytes(r, bytes, &size);
  unsigned char *out = malloc(width * height * 4);
  if (!out) {
    zx_error("out of memory");
  }
  for (size_t row = 0; row < height; row++) {
    const unsigned char *line =
        from + (size_t)(y + floor(row * h / (double)height)) * stride;
    for (size_t column = 0; column < width; column++) {
      const unsigned char *p =
          line + 4 * (size_t)(x + floor(column * w / (double)width));
      unsigned char *to = out + 4 * (row * width + column);
      to[0] = p[swap ? 2 : 0];
      to[1] = p[1];
      to[2] = p[swap ? 0 : 2];
      to[3] = p[3];
    }
  }
  ZxValue result = zx_numeric_array(r, ZX_TA_U8, out, width * height * 4);
  free(out);
  return result;
}
