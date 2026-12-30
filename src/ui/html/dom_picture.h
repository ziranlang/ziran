/* Pictures for ImageDecoder, as rows of blue, green, red and alpha. The script in
 * library/pictures.js takes files with several pictures apart. */
static int picture_channel(unsigned value, unsigned alpha) {
  return (int)((value * alpha + 127) / 255);
}

/* picture(type, file): [width, height, pixels], or null if it cannot be read. Without a
 * file it says whether this computer reads the type at all. */
static ZxValue read_picture(ZxRuntime *r, const ZxValue *args, size_t count) {
  image_backend();
  char mime[64];
  member_name(args[0], mime);
  void *loader =
      decoder.loader_new(strcmp(mime, "image/jpg") ? mime : "image/jpeg", NULL);
  if (count < 2) {
    if (loader) {
      decoder.close(loader, NULL);
      decoder.unref(loader);
    }
    return zx_boolean(loader != NULL);
  }
  if (!loader) {
    return zx_null();
  }
  int bounded = 1;
  decoder.connect(loader, "size-prepared", (void (*)(void))image_prepared, &bounded,
                  NULL, 0);
  size_t size;
  const unsigned char *file = codec_bytes(r, args[1], &size);
  int read = decoder.write(loader, file, size, NULL);
  int closed = decoder.close(loader, NULL);
  void *pixels = decoder.pixels(loader);
  ZxValue result = zx_null();
  int w = pixels ? decoder.width(pixels) : 0, h = pixels ? decoder.height(pixels) : 0;
  int channels = pixels ? decoder.channels(pixels) : 0;
  if (read && closed && bounded && image_dimensions(w, h) &&
      (channels == 3 || channels == 4)) {
    unsigned char *out = malloc((size_t)w * h * 4), *to = out;
    if (!out) {
      zx_error("out of memory");
    }
    const unsigned char *from = decoder.read(pixels);
    int pitch = decoder.stride(pixels);
    for (int y = 0; y < h; y++) {
      const unsigned char *p = from + (size_t)y * pitch;
      for (int x = 0; x < w; x++, p += channels, to += 4) {
        to[0] = p[2];
        to[1] = p[1];
        to[2] = p[0];
        to[3] = channels == 4 ? p[3] : 255;
      }
    }
    ZxValue parts[] = {zx_number(w), zx_number(h),
                       zx_numeric_array(r, ZX_TA_U8, out, (size_t)w * h * 4)};
    free(out);
    result = zx_array(r, parts, 3);
  }
  decoder.unref(loader);
  return result;
}

/* compose(pixels, width, picture, [x, y, w, h], blend, whole): lays the picture over
 * the pixels. A whole one covers them all and is clear outside its place. */
static ZxValue compose_picture(ZxRuntime *r, const ZxValue *args) {
  size_t size, length;
  unsigned char *pixels = (unsigned char *)codec_bytes(r, args[0], &size);
  long width = (long)args[1].number, place[4];
  long height = (long)(size / 4) / (width ? width : 1);
  ZxValue *picture = args[2].heap->items;
  const unsigned char *from = codec_bytes(r, picture[2], &length);
  long w = (long)picture[0].number, h = (long)picture[1].number;
  for (int i = 0; i < 4; i++) {
    place[i] = (long)args[3].heap->items[i].number;
  }
  int blend = zx_truth(args[4]), whole = zx_truth(args[5]);
  for (long y = 0; y < place[3] && place[1] + y < height; y++) {
    for (long x = 0; x < place[2] && place[0] + x < width; x++) {
      long sx = whole ? place[0] + x : x, sy = whole ? place[1] + y : y;
      if (sx >= w || sy >= h) {
        continue;
      }
      const unsigned char *p = from + 4 * (sy * w + sx);
      unsigned char *to = pixels + 4 * ((place[1] + y) * width + place[0] + x);
      if (!blend || p[3] == 255) {
        memcpy(to, p, 4);
      } else if (p[3]) {
        unsigned under = (unsigned)picture_channel(to[3], 255u - p[3]);
        unsigned alpha = p[3] + under;
        for (int k = 0; k < 3; k++) {
          to[k] = (unsigned char)((p[k] * p[3] + to[k] * under + alpha / 2) / alpha);
        }
        to[3] = (unsigned char)alpha;
      }
    }
  }
  return zx_void();
}

static ZxValue opaque_pixels(ZxRuntime *r, ZxValue value) {
  size_t size;
  const unsigned char *pixels = codec_bytes(r, value, &size);
  for (size_t i = 3; i < size; i += 4) {
    if (pixels[i] != 255) {
      return zx_boolean(0);
    }
  }
  return zx_boolean(1);
}
