/* Canvas pixels are native-endian premultiplied ARGB. ImageData is always
 * straight-alpha RGBA, including when the source rectangle crosses an edge. */
static ZxValue canvas_bytes(ZxRuntime *r, int kind, size_t size) {
  ZxValue args[] = {zx_number(kind), zx_number(ZX_TA_NEW), zx_number(size)};
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY), args, 3);
}

static ZxValue canvas_image_data(ZxRuntime *r, int w, int h, ZxValue bytes) {
  canvas_dimensions(r, w, h);
  if (!w || !h) {
    dom_exception(r, "IndexSizeError", "ImageData needs positive dimensions");
  }
  size_t size = (size_t)w * h * 4;
  if (bytes.type == ZX_VOID) {
    bytes = canvas_bytes(r, ZX_TA_CLAMPED, size);
  } else if (field(r, bytes, "length").number != size) {
    dom_exception(r, "IndexSizeError", "ImageData buffer size mismatch");
  }
  ZxValue image = zx_object(r, NULL, NULL, 0);
  canvas_prototype(r, image, "ImageData");
  put(r, image, "width", zx_number(w));
  put(r, image, "height", zx_number(h));
  put(r, image, "colorSpace", zx_utf8(r, "srgb"));
  put(r, image, "data", bytes);
  return image;
}

static ZxValue canvas_read_pixels(ZxRuntime *r, Canvas *c, int x, int y, int w, int h) {
  int64_t left = x, top = y;
  if (w < 0) {
    left += w;
    w = -w;
  }
  if (h < 0) {
    top += h;
    h = -h;
  }
  ZxValue image = canvas_image_data(r, w, h, zx_void());
  if (c->pending_opaque) {
    return image;
  }
  ZxValue bytes = field(r, image, "data");
  ZxRoots roots = {r->roots, &image, 1};
  r->roots = &roots;
  raster.surface_flush(c->surface);
  unsigned char *data = raster.image_surface_get_data(c->surface);
  int stride = raster.image_surface_get_stride(c->surface);
  for (int j = 0; j < h; j++) {
    int64_t sy = top + j;
    if (sy < 0 || sy >= c->height) {
      continue;
    }
    const uint32_t *row = (const uint32_t *)(data + sy * stride);
    for (int i = 0; i < w; i++) {
      int64_t sx = left + i;
      if (sx < 0 || sx >= c->width) {
        continue;
      }
      uint32_t pixel = row[sx];
      unsigned alpha = c->opaque ? 255 : pixel >> 24;
      size_t offset = ((size_t)j * w + i) * 4;
      if (alpha) {
        for (int k = 0; k < 3; k++) {
          unsigned channel = (pixel >> (16 - 8 * k)) & 255;
          zx_set(r, bytes, zx_number(offset + k),
                 zx_number((channel * 255 + alpha / 2) / alpha));
        }
        zx_set(r, bytes, zx_number(offset + 3), zx_number(alpha));
      }
    }
  }
  r->roots = roots.parent;
  return image;
}

static void canvas_write_pixels(ZxRuntime *r, Canvas *c, ZxValue image, int x, int y,
                                const double *dirty) {
  int w = canvas_integer(field(r, image, "width").number),
      h = canvas_integer(field(r, image, "height").number);
  canvas_dimensions(r, w, h);
  ZxValue bytes = field(r, image, "data");
  if (bytes.type != ZX_USERDATA || field(r, bytes, "length").number != 4.0 * w * h) {
    dom_exception(r, "TypeError", "invalid ImageData buffer");
  }
  c->pending_opaque = 0;
  int left = 0, top = 0;
  if (dirty) {
    left = canvas_integer(fmax(0, fmin(dirty[0], dirty[0] + dirty[2])));
    top = canvas_integer(fmax(0, fmin(dirty[1], dirty[1] + dirty[3])));
    w = canvas_integer(fmin(w, fmax(dirty[0], dirty[0] + dirty[2])));
    h = canvas_integer(fmin(h, fmax(dirty[1], dirty[1] + dirty[3])));
  }
  int pitch = canvas_integer(field(r, image, "width").number);
  raster.surface_flush(c->surface);
  unsigned char *data = raster.image_surface_get_data(c->surface);
  int stride = raster.image_surface_get_stride(c->surface);
  for (int j = top; j < h; j++) {
    int64_t dy = (int64_t)y + j;
    if (dy < 0 || dy >= c->height) {
      continue;
    }
    uint32_t *row = (uint32_t *)(data + dy * stride);
    for (int i = left; i < w; i++) {
      int64_t dx = (int64_t)x + i;
      if (dx < 0 || dx >= c->width) {
        continue;
      }
      size_t offset = ((size_t)j * pitch + i) * 4;
      unsigned alpha =
          (unsigned)canvas_integer(zx_get(r, bytes, zx_number(offset + 3)).number) &
          255;
      uint32_t pixel = alpha << 24;
      for (int k = 0; k < 3; k++) {
        unsigned channel =
            (unsigned)canvas_integer(zx_get(r, bytes, zx_number(offset + k)).number) &
            255;
        pixel |= ((channel * alpha + 127) / 255) << (16 - k * 8);
      }
      row[dx] = pixel;
    }
  }
  raster.surface_mark_dirty(c->surface);
}

/* Capture the input before painting when the destination is also the source. */
static void canvas_draw_image(Canvas *c, Canvas *source, double sx, double sy,
                              double sw, double sh, double x, double y, double w,
                              double h) {
  if (!sw || !sh || !w || !h || !source->width || !source->height) {
    return;
  }
  c->pending_opaque = 0;
  if (sw < 0) {
    sx += sw;
    sw = -sw;
  }
  if (sh < 0) {
    sy += sh;
    sh = -sh;
  }
  if (w < 0) {
    x += w;
    w = -w;
  }
  if (h < 0) {
    y += h;
    h = -h;
  }
  cairo_surface_t *image = source->surface;
  if (source == c) {
    image =
        raster.image_surface_create(CAIRO_FORMAT_ARGB32, source->width, source->height);
    cairo_t *copy = raster.create(image);
    raster.set_source_surface(copy, source->surface, 0, 0);
    raster.paint(copy);
    raster.destroy(copy);
  }
  cairo_t *cr = c->cr;
  cairo_path_t *path = raster.copy_path(cr);
  raster.save(cr);
  raster.new_path(cr);
  raster.rectangle(cr, x, y, w, h);
  raster.clip(cr);
  raster.translate(cr, x, y);
  raster.scale(cr, w / sw, h / sh);
  raster.set_source_surface(cr, image, -sx, -sy);
  cairo_filter_t filter = !c->state->smooth                    ? CAIRO_FILTER_NEAREST
                          : !strcmp(c->state->quality, "high") ? CAIRO_FILTER_BEST
                          : !strcmp(c->state->quality, "medium")
                              ? CAIRO_FILTER_GOOD
                              : CAIRO_FILTER_BILINEAR;
  raster.pattern_set_filter(raster.get_source(cr), filter);
  raster.paint_with_alpha(cr, c->state->alpha);
  raster.restore(cr);
  raster.append_path(cr, path);
  raster.path_destroy(path);
  if (source == c) {
    raster.surface_destroy(image);
  }
}

typedef struct {
  unsigned char *data;
  size_t size, capacity;
} CanvasPng;

static cairo_status_t canvas_png_write(void *closure, const unsigned char *data,
                                       unsigned n) {
  CanvasPng *png = closure;
  if (n > SIZE_MAX / 2 - png->size) {
    return CAIRO_STATUS_WRITE_ERROR;
  }
  if (png->size + n > png->capacity) {
    size_t capacity = 2 * (png->size + n);
    void *grown = realloc(png->data, capacity);
    if (!grown) {
      return CAIRO_STATUS_NO_MEMORY;
    }
    png->capacity = capacity;
    png->data = grown;
  }
  memcpy(png->data + png->size, data, n);
  png->size += n;
  return CAIRO_STATUS_SUCCESS;
}

static ZxValue canvas_png_url(ZxRuntime *r, Canvas *c) {
  if (!c->width || !c->height) {
    return zx_utf8(r, "data:,");
  }
  CanvasPng png = {0};
  if (raster.surface_write_to_png_stream(c->surface, canvas_png_write, &png)) {
    free(png.data);
    dom_exception(r, "EncodingError", "cannot encode canvas as PNG");
  }
  ZxValue bytes = canvas_bytes(r, ZX_TA_U8, png.size);
  ZxRoots roots = {r->roots, &bytes, 1};
  r->roots = &roots;
  for (size_t i = 0; i < png.size; i++) {
    zx_set(r, bytes, zx_number(i), zx_number(png.data[i]));
  }
  free(png.data);
  ZxValue encoded = zx_view_base64(r, bytes);
  r->roots = roots.parent;
  return zx_join_strings(r, zx_utf8(r, "data:image/png;base64,"), encoded);
}

/* Convert the ImageBitmapOptions dictionary in Web IDL member order. A
 * missing dimension preserves the crop's aspect ratio. Zero is an error. */
static int bitmap_choice(ZxRuntime *r, ZxValue options, const char *key,
                         const char *const choices[], size_t count) {
  ZxValue v = field(r, options, key);
  if (v.type == ZX_VOID) {
    return 0;
  }
  ZxValue text = zx_text(r, v);
  for (size_t i = 0; i < count; i++) {
    if (zx_same_value(text, zx_utf8(r, choices[i]))) {
      return (int)i;
    }
  }
  dom_exception(r, "TypeError", "Invalid image bitmap option");
}

static double bitmap_dimension(ZxRuntime *r, ZxValue options, const char *key) {
  ZxValue v = field(r, options, key);
  if (v.type == ZX_VOID) {
    return -1;
  }
  double n = trunc(webidl_number(r, v).number);
  if (!isfinite(n) || n < 0 || n > UINT32_MAX) {
    dom_exception(r, "TypeError",
                  "Bitmap dimension is outside the unsigned long range");
  }
  return n;
}

static ZxValue canvas_make_bitmap(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)fn;
  if (!count || count == 3 || count == 4) {
    dom_exception(r, "TypeError", "Expected an image or an image and a crop rectangle");
  }
  int crop = count >= 5;
  int x = 0, y = 0, w = 0, h = 0;
  if (crop) {
    x = canvas_integer(webidl_number(r, args[1]).number);
    y = canvas_integer(webidl_number(r, args[2]).number);
    w = canvas_integer(webidl_number(r, args[3]).number);
    h = canvas_integer(webidl_number(r, args[4]).number);
    if (w < 0) {
      x = canvas_integer((double)x + w);
      w = -w;
    }
    if (h < 0) {
      y = canvas_integer((double)y + h);
      h = -h;
    }
  }
  size_t index = crop ? 5 : 1;
  ZxValue options = count > index ? args[index] : zx_void();
  double width = -1, height = -1;
  int flip = 0, quality = 0;
  if (options.type != ZX_VOID && options.type != ZX_NULL) {
    if (!webidl_object(options)) {
      dom_exception(r, "TypeError", "Expected ImageBitmapOptions");
    }
    static const char *const conversion[] = {"default", "none"};
    static const char *const orientation[] = {"from-image", "flipY", "none"};
    static const char *const alpha[] = {"default", "none", "premultiply"};
    static const char *const qualities[] = {"low", "pixelated", "medium", "high"};
    bitmap_choice(r, options, "colorSpaceConversion", conversion, 2);
    flip = bitmap_choice(r, options, "imageOrientation", orientation, 3) == 1;
    bitmap_choice(r, options, "premultiplyAlpha", alpha, 3);
    height = bitmap_dimension(r, options, "resizeHeight");
    quality = bitmap_choice(r, options, "resizeQuality", qualities, 4);
    width = bitmap_dimension(r, options, "resizeWidth");
  }
  if (crop && (!w || !h)) {
    dom_exception(r, "RangeError", "Empty bitmap crop");
  }
  /* Getters can close the source or resize a canvas. Read it only after
   * conversion, and finish the snapshot before returning the promise. */
  Canvas *input = zx_userdata_data(args[0], &canvas_class);
  if (input && input->closed) {
    dom_exception(r, "InvalidStateError", "The bitmap is closed");
  }
  Canvas *source = canvas_source(r, args[0]);
  int sw = source ? source->width : canvas_integer(field(r, args[0], "width").number);
  int sh = source ? source->height : canvas_integer(field(r, args[0], "height").number);
  if (!sw || !sh || !width || !height) {
    dom_exception(r, "InvalidStateError", "Empty image bitmap");
  }
  if (!crop) {
    w = sw;
    h = sh;
  }
  if (width < 0) {
    width = height < 0 ? w : ceil(height * w / h);
  }
  if (height < 0) {
    height = ceil(width * h / w);
  }
  int dw = canvas_integer(width), dh = canvas_integer(height);
  canvas_dimensions(r, dw, dh);
  ZxValue image = canvas_new(r, CANVAS_BITMAP, NULL, w, h);
  ZxRoots roots = {r->roots, &image, 1};
  r->roots = &roots;
  Canvas *bitmap = zx_userdata_data(image, &canvas_class);
  if (source) {
    canvas_draw_image(bitmap, source, x, y, w, h, 0, 0, w, h);
  } else {
    canvas_write_pixels(r, bitmap, args[0], -x, -y, NULL);
  }
  if (flip || dw != w || dh != h) {
    /* Clamp at crop edges so interpolation cannot sample adjacent pixels
     * or blend opaque borders with transparent black. */
    static const cairo_filter_t filters[] = {CAIRO_FILTER_BILINEAR,
                                             CAIRO_FILTER_NEAREST, CAIRO_FILTER_GOOD,
                                             CAIRO_FILTER_BEST};
    ZxValue result = canvas_new(r, CANVAS_BITMAP, NULL, dw, dh);
    Canvas *dst = zx_userdata_data(result, &canvas_class);
    cairo_t *cr = dst->cr;
    raster.save(cr);
    if (flip) {
      raster.translate(cr, 0, dh);
    }
    raster.scale(cr, (double)dw / w, (double)(flip ? -dh : dh) / h);
    raster.set_source_surface(cr, bitmap->surface, 0, 0);
    raster.pattern_set_extend(raster.get_source(cr), CAIRO_EXTEND_PAD);
    raster.pattern_set_filter(raster.get_source(cr), filters[quality]);
    raster.paint(cr);
    raster.restore(cr);
    image = result;
  }
  r->roots = roots.parent;
  return image;
}
