/* Packed RGB frames retain their own row layout. A raw buffer constructor
 * imports only the visible rectangle. A frame-based constructor keeps coded
 * dimensions and shares storage even when selecting a different rectangle. */
enum {
  VF_FORMAT,
  VF_TIMESTAMP,
  VF_DURATION,
  VF_WIDTH,
  VF_HEIGHT,
  VF_DISPLAY_W,
  VF_DISPLAY_H,
  VF_CODED,
  VF_VISIBLE,
  VF_COLOR,
  VF_BYTES,
  VF_STRIDE,
  VF_PROTO,
  VF_DOC,
  VF_COLOR_PROTO,
  VF_PICTURE, /* as a bitmap, once a canvas drew it */
  VF_SIZE
};

static const char *const vf_props[] = {
    "format",       "timestamp",     "duration",  "codedWidth",  "codedHeight",
    "displayWidth", "displayHeight", "codedRect", "visibleRect", "colorSpace"};

typedef struct {
  size_t x, y, w, h;
} VideoRegion;

typedef struct {
  size_t offset, stride, size;
} VideoPlane;

static VideoRegion vf_region(ZxRuntime *r, ZxValue rect, VideoRegion bounds) {
  if (rect.type == ZX_VOID) {
    return bounds;
  }
  if (!webidl_object(rect)) {
    dom_exception(r, "TypeError", "Invalid frame rectangle");
  }
  size_t v[4];
  for (int i = 0; i < 4; i++) {
    ZxValue member = field(r, rect, rect_names[i]);
    v[i] = member.type == ZX_VOID ? 0 : (size_t)codec_integer(r, member, 0, 0x1p32);
  }
  if (!v[2] || !v[3] || v[0] >= bounds.w || v[1] >= bounds.h ||
      v[2] > bounds.w - v[0] || v[3] > bounds.h - v[1]) {
    dom_exception(r, "TypeError", "Rectangle is outside the frame");
  }
  return (VideoRegion){v[0], v[1], v[2], v[3]};
}

static ZxValue vf_rect(ZxRuntime *r, Node *doc, VideoRegion region) {
  ZxValue v[] = {zx_number((double)region.x), zx_number((double)region.y),
                 zx_number((double)region.w), zx_number((double)region.h)};
  return make_rect(r, doc, 0, v);
}

static VideoPlane vf_plane(ZxRuntime *r, ZxValue layout, VideoRegion region) {
  size_t offset = 0, stride = region.w * 4;
  if (layout.type != ZX_VOID) {
    if (layout.type != ZX_ARRAY || layout.heap->length != 1 ||
        !webidl_object(layout.heap->items[0])) {
      dom_exception(r, "TypeError", "Packed pixels require one plane");
    }
    ZxValue item = layout.heap->items[0];
    offset = (size_t)codec_integer(r, field(r, item, "offset"), 0, 0x1p32);
    stride = (size_t)codec_integer(r, field(r, item, "stride"), 0, 0x1p32);
  }
  if (stride < region.w * 4 || region.h > (UINT32_MAX - offset) / stride) {
    dom_exception(r, "TypeError", "Invalid video plane stride or offset");
  }
  return (VideoPlane){offset, stride, offset + stride * region.h};
}

static ZxValue vf_format(ZxRuntime *r, ZxValue format) {
  format = codec_enum(r, format, "RGBA RGBX BGRA BGRX I420 I420A I422 I444 NV12");
  char name[64];
  member_name(format, name);
  if (!token_in("RGBA RGBX BGRA BGRX", name)) {
    dom_exception(r, "NotSupportedError", "Unsupported planar video format");
  }
  return format;
}

static ZxValue vf_color(ZxRuntime *r, ZxValue proto, ZxValue init) {
  if (init.type == ZX_VOID) {
    init = zx_object(r, NULL, NULL, 0);
    put(r, init, "matrix", zx_utf8(r, "rgb"));
    put(r, init, "fullRange", zx_boolean(1));
    put(r, init, "primaries", zx_utf8(r, "bt709"));
    put(r, init, "transfer", zx_utf8(r, "iec61966-2-1"));
  }
  return codec_color(r, proto, init);
}

static void vf_display(ZxRuntime *r, ZxValue *s, ZxValue init, size_t width,
                       size_t height) {
  ZxValue w = field(r, init, "displayWidth"), h = field(r, init, "displayHeight");
  if ((w.type == ZX_VOID) != (h.type == ZX_VOID)) {
    dom_exception(r, "TypeError", "Expected both display dimensions");
  }
  s[VF_DISPLAY_W] =
      zx_number(w.type == ZX_VOID ? (double)width : codec_integer(r, w, 1, 0x1p32));
  s[VF_DISPLAY_H] =
      zx_number(h.type == ZX_VOID ? (double)height : codec_integer(r, h, 1, 0x1p32));
}

static ZxValue vf_import(ZxRuntime *r, ZxValue view, VideoPlane layout,
                         VideoRegion visible) {
  size_t size;
  const unsigned char *source = codec_bytes(r, view, &size);
  if (size < layout.size) {
    dom_exception(r, "TypeError", "Video frame buffer too small");
  }
  size_t stride = visible.w * 4;
  ZxValue init[] = {zx_number(ZX_TA_U8), zx_number(ZX_TA_NEW),
                    zx_number((double)(stride * visible.h))};
  ZxValue result = zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY), init, 3);
  unsigned char *out = codec_bytes(r, result, &size);
  source = codec_bytes(r, view, &size);
  for (size_t row = 0; row < visible.h; row++) {
    memcpy(out + row * stride,
           source + layout.offset + (row + visible.y) * layout.stride + visible.x * 4,
           stride);
  }
  return result;
}

static ZxValue construct_vf(ZxRuntime *r, ZxValue ctor, ZxValue args) {
  ZxValue *a = args.heap->items;
  if (!args.heap->length || (args.heap->length > 1 && !webidl_object(a[1]) &&
                             a[1].type != ZX_VOID && a[1].type != ZX_NULL)) {
    dom_exception(r, "TypeError", "Expected frame source and options");
  }
  ZxValue init =
      args.heap->length > 1 && webidl_object(a[1]) ? a[1] : zx_object(r, NULL, NULL, 0);
  ZxValue keys[] = {a[0], host_state(r).heap->items[HOST_VIDEO_FRAME_KEY]};
  ZxValue previous = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2);
  int clone = previous.type == ZX_ARRAY;
  ZxValue state = zx_array(r, clone ? previous.heap->items : NULL, VF_SIZE);
  ZxRoots keep = {r->roots, &state, 1};
  r->roots = &keep;
  ZxValue *s = state.heap->items;
  s[VF_DOC] = ctor.heap->items[1];
  s[VF_COLOR_PROTO] = ctor.heap->items[2];
  s[VF_PROTO] = field(r, ctor, "prototype");
  s[VF_PICTURE] = zx_void();
  Node *doc = unwrap(s[VF_DOC]);
  ZxValue timestamp = field(r, init, "timestamp"),
          duration = field(r, init, "duration");
  if (!clone || timestamp.type != ZX_VOID) {
    s[VF_TIMESTAMP] = codec_time(r, timestamp, 0);
  }
  if (!clone || duration.type != ZX_VOID) {
    s[VF_DURATION] = codec_time(r, duration, 1);
  }
  ZxValue rect = field(r, init, "visibleRect");
  Canvas *canvas = clone ? NULL : canvas_source(r, a[0]);
  if (canvas) {
    if (canvas->lost || !canvas->surface || !canvas->width || !canvas->height) {
      dom_exception(r, "InvalidStateError", "Canvas is unavailable");
    }
    VideoRegion bounds = {0, 0, canvas->width, canvas->height};
    // Capture a private pixel snapshot before invoking any nested option getters.
    ZxValue image =
        canvas_read_pixels(r, canvas, 0, 0, canvas->width, canvas->height, zx_void());
    s[VF_BYTES] = codec_view(r, field(r, image, "data"), 1);
    s[VF_WIDTH] = zx_number(bounds.w);
    s[VF_HEIGHT] = zx_number(bounds.h);
    s[VF_CODED] = s[VF_VISIBLE] = vf_rect(r, doc, bounds);
    s[VF_DISPLAY_W] = s[VF_WIDTH];
    s[VF_DISPLAY_H] = s[VF_HEIGHT];
    s[VF_STRIDE] = zx_number(bounds.w * 4);
    s[VF_FORMAT] = zx_utf8(r, canvas->opaque ? "RGBX" : "RGBA");
    s[VF_COLOR] = vf_color(r, s[VF_COLOR_PROTO], zx_void());
  }
  if (clone || canvas) {
    if (s[VF_BYTES].type == ZX_VOID) {
      dom_exception(r, "InvalidStateError", "VideoFrame is closed");
    }
    VideoRegion bounds = {0, 0, (size_t)s[VF_WIDTH].number,
                          (size_t)s[VF_HEIGHT].number};
    size_t w = (size_t)s[VF_DISPLAY_W].number, h = (size_t)s[VF_DISPLAY_H].number;
    if (rect.type != ZX_VOID) {
      VideoRegion region = vf_region(r, rect, bounds);
      s[VF_VISIBLE] = vf_rect(r, doc, region);
      w = region.w;
      h = region.h;
    }
    vf_display(r, s, init, w, h);
    ZxValue alpha = field(r, init, "alpha");
    if (alpha.type != ZX_VOID &&
        zx_same_value(codec_enum(r, alpha, "keep discard"), zx_utf8(r, "discard"))) {
      s[VF_FORMAT] = zx_utf8(r, s[VF_FORMAT].heap->text[0] == 'R' ? "RGBX" : "BGRX");
    }
  } else {
    s[VF_FORMAT] = vf_format(r, field(r, init, "format"));
    size_t w = (size_t)codec_integer(r, field(r, init, "codedWidth"), 1, 0x1p32),
           h = (size_t)codec_integer(r, field(r, init, "codedHeight"), 1, 0x1p32);
    if (w > UINT32_MAX / 4 || h > UINT32_MAX / (4 * w)) {
      dom_exception(r, "TypeError", "Oversized video frame");
    }
    VideoRegion bounds = {0, 0, w, h}, visible = vf_region(r, rect, bounds);
    VideoPlane layout = vf_plane(r, field(r, init, "layout"), bounds);
    vf_display(r, s, init, visible.w, visible.h);
    s[VF_COLOR] = vf_color(r, s[VF_COLOR_PROTO], field(r, init, "colorSpace"));
    s[VF_WIDTH] = zx_number((double)visible.w);
    s[VF_HEIGHT] = zx_number((double)visible.h);
    s[VF_CODED] = s[VF_VISIBLE] =
        vf_rect(r, doc, (VideoRegion){0, 0, visible.w, visible.h});
    s[VF_STRIDE] = zx_number((double)(visible.w * 4));
    s[VF_BYTES] = codec_view(r, a[0], 1);
    s[VF_BYTES] = vf_import(r, s[VF_BYTES], layout, visible);
  }
  ZxValue result = codec_object(r, CODEC_VIDEO, state, s[VF_PROTO]);
  r->roots = keep.parent;
  return result;
}

/* The bitmap of VALUE if that is a video frame, for a canvas that draws it. */
static ZxValue video_frame_picture(ZxRuntime *r, ZxValue value) {
  ZxValue keys[] = {value, host_state(r).heap->items[HOST_VIDEO_FRAME_KEY]};
  ZxValue state = value.type == ZX_OBJECT || value.type == ZX_USERDATA
                      ? zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2)
                      : zx_void();
  if (state.type != ZX_ARRAY) {
    return zx_void();
  }
  ZxValue *s = state.heap->items;
  if (s[VF_BYTES].type == ZX_VOID) {
    dom_exception(r, "InvalidStateError", "VideoFrame is closed");
  }
  if (s[VF_PICTURE].type != ZX_VOID) {
    return s[VF_PICTURE];
  }
  ZxValue *visible = rect_state(r, s[VF_VISIBLE], 0);
  size_t x = (size_t)visible[0].number, y = (size_t)visible[1].number,
         w = (size_t)visible[2].number, h = (size_t)visible[3].number, size;
  s[VF_PICTURE] = canvas_new(r, CANVAS_BITMAP, NULL, (int)w, (int)h);
  Canvas *picture = zx_userdata_data(s[VF_PICTURE], &canvas_class);
  const unsigned char *bytes = codec_bytes(r, s[VF_BYTES], &size);
  int swap = s[VF_FORMAT].heap->text[0] == 'B',
      solid = s[VF_FORMAT].heap->text[3] == 'X';
  raster.surface_flush(picture->surface);
  unsigned char *data = raster.image_surface_get_data(picture->surface);
  int stride = raster.image_surface_get_stride(picture->surface);
  for (size_t j = 0; j < h; j++) {
    uint32_t *row = (uint32_t *)(data + j * (size_t)stride);
    const unsigned char *p = bytes + (y + j) * (size_t)s[VF_STRIDE].number + x * 4;
    for (size_t i = 0; i < w; i++, p += 4) {
      unsigned alpha = solid ? 255 : p[3], red = p[swap ? 2 : 0],
               blue = p[swap ? 0 : 2];
      row[i] = alpha << 24 | (red * alpha + 127) / 255 << 16 |
               (p[1] * alpha + 127) / 255 << 8 | (blue * alpha + 127) / 255;
    }
  }
  raster.surface_mark_dirty(picture->surface);
  return s[VF_PICTURE];
}

/* Conversion through a premultiplied 8-bit surface quantizes translucent
 * colors. Direct copies preserve even the RGB values of transparent pixels. */
static unsigned char vf_channel(unsigned c, unsigned alpha) {
  if (!alpha) {
    return 0;
  }
  unsigned premultiplied = (c * alpha + 127) / 255;
  return (unsigned char)((premultiplied * 255 + alpha / 2) / alpha);
}

static ZxValue vf_copy(ZxRuntime *r, ZxValue *s, ZxValue opts, ZxValue dest, int copy) {
  if (opts.type != ZX_VOID && opts.type != ZX_NULL && !webidl_object(opts)) {
    dom_exception(r, "TypeError", "Expected video copy options");
  }
  ZxValue format = webidl_object(opts) ? field(r, opts, "format") : zx_void();
  if (format.type != ZX_VOID) {
    format = vf_format(r, format);
  }
  ZxValue space = webidl_object(opts) ? field(r, opts, "colorSpace") : zx_void();
  if (space.type != ZX_VOID) {
    space = codec_enum(r, space, "srgb display-p3");
    if (!zx_same_value(space, zx_utf8(r, "srgb"))) {
      dom_exception(r, "NotSupportedError", "Unsupported color conversion");
    }
  }
  ZxValue requested = webidl_object(opts) ? field(r, opts, "rect") : zx_void();
  ZxValue layout = webidl_object(opts) ? field(r, opts, "layout") : zx_void();
  if (s[VF_BYTES].type == ZX_VOID) {
    dom_exception(r, "InvalidStateError", "VideoFrame is closed");
  }
  VideoRegion bounds = {0, 0, (size_t)s[VF_WIDTH].number, (size_t)s[VF_HEIGHT].number};
  ZxValue *v = rect_state(r, s[VF_VISIBLE], 0);
  VideoRegion region = requested.type == ZX_VOID
                           ? (VideoRegion){(size_t)v[0].number, (size_t)v[1].number,
                                           (size_t)v[2].number, (size_t)v[3].number}
                           : vf_region(r, requested, bounds);
  VideoPlane plane = vf_plane(r, layout, region);
  ZxValue view = copy ? codec_view(r, dest, 1) : zx_void();
  if (s[VF_BYTES].type == ZX_VOID) {
    dom_exception(r, "InvalidStateError", "VideoFrame is closed");
  }
  if (!copy) {
    return zx_number((double)plane.size);
  }
  int convert = format.type != ZX_VOID && !zx_same_value(format, s[VF_FORMAT]);
  int swap = convert && format.heap->text[0] != s[VF_FORMAT].heap->text[0];
  size_t stride = (size_t)s[VF_STRIDE].number, capacity, size;
  unsigned char *out = codec_bytes(r, view, &capacity);
  const unsigned char *source = codec_bytes(r, s[VF_BYTES], &size);
  if (capacity < plane.size) {
    dom_exception(r, "TypeError", "Frame destination too small");
  }
  for (size_t row = 0; row < region.h; row++) {
    const unsigned char *pixel = source + (region.y + row) * stride + region.x * 4;
    unsigned char *dst = out + plane.offset + row * plane.stride;
    if (!convert) {
      memcpy(dst, pixel, region.w * 4);
      continue;
    }
    for (size_t x = 0; x < region.w; x++, pixel += 4, dst += 4) {
      unsigned char alpha = s[VF_FORMAT].heap->text[3] == 'X' ? 255 : pixel[3];
      dst[0] = vf_channel(pixel[swap ? 2 : 0], alpha);
      dst[1] = vf_channel(pixel[1], alpha);
      dst[2] = vf_channel(pixel[swap ? 0 : 2], alpha);
      dst[3] = alpha;
    }
  }
  ZxValue result = zx_object(r, NULL, NULL, 0);
  put(r, result, "offset", zx_number((double)plane.offset));
  put(r, result, "stride", zx_number((double)plane.stride));
  return zx_array(r, &result, 1);
}

static ZxValue vf_member(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items;
  ZxValue *s = webidl_state(r, a[0], HOST_VIDEO_FRAME_KEY).heap->items;
  if (args[0].type == ZX_NUMBER) {
    return s[(int)args[0].number];
  }
  char op[64];
  member_name(args[0], op);
  if (!strcmp(op, "close")) {
    if (s[VF_BYTES].type != ZX_VOID) {
      s[VF_BYTES] = s[VF_PICTURE] = zx_void();
      s[VF_FORMAT] = s[VF_CODED] = s[VF_VISIBLE] = zx_null();
      s[VF_WIDTH] = s[VF_HEIGHT] = s[VF_DISPLAY_W] = s[VF_DISPLAY_H] = zx_number(0);
      s[VF_COLOR] = codec_color(r, s[VF_COLOR_PROTO], zx_void());
    }
    return zx_void();
  }
  if (s[VF_BYTES].type == ZX_VOID) {
    dom_exception(r, "InvalidStateError", "VideoFrame is closed");
  }
  if (!strcmp(op, "clone")) {
    return codec_object(r, CODEC_VIDEO, zx_array(r, s, VF_SIZE), s[VF_PROTO]);
  }
  int copy = !strcmp(op, "copyTo");
  if (copy && args[1].heap->length < 2) {
    dom_exception(r, "TypeError", "Missing destination");
  }
  size_t index = copy ? 2 : 1;
  return vf_copy(r, s, args[1].heap->length > index ? a[index] : zx_void(),
                 copy ? a[1] : zx_void(), copy);
}

static ZxValue vf_promise(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  ZxValue outcome;
  if (!zx_protected_call(r, zx_native_closure(r, vf_member, NULL, 0), args, count,
                         &outcome)) {
    return zx_promise_reject(r, zx_promise_new(r), outcome);
  }
  return zx_promise_resolve(r, zx_promise_new(r), outcome);
}

static void vf_members(ZxRuntime *r, ZxValue proto) {
  for (int i = 0; i < VF_BYTES; i++) {
    webidl_getter(r, proto, vf_props[i], vf_member, i);
  }
  om_method(r, proto, "clone", vf_member, zx_utf8(r, "clone"), 0);
  om_method(r, proto, "close", vf_member, zx_utf8(r, "close"), 0);
  om_method(r, proto, "allocationSize", vf_member, zx_utf8(r, "allocationSize"), 0);
  om_method(r, proto, "copyTo", vf_promise, zx_utf8(r, "copyTo"), 1);
}
