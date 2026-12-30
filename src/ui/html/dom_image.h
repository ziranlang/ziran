/* Decode embedded resources with the same pixel loader as the X11 image host.
 * Resolve it on first use so command-line programs need no display connection
 * or linked UI library. The decoded Cairo surface also serves drawImage(). */
#include <dlfcn.h>

static struct {
  void *library;
  void *(*loader_new)(const char *, void **);
  void (*set_size)(void *, int, int);
  int (*write)(void *, const unsigned char *, size_t, void **);
  int (*close)(void *, void **);
  void *(*pixels)(void *);
  int (*width)(const void *);
  int (*height)(const void *);
  int (*channels)(const void *);
  int (*stride)(const void *);
  const unsigned char *(*read)(const void *);
  unsigned long (*connect)(void *, const char *, void (*)(void), void *,
                           void (*)(void *, void *), int);
  void (*unref)(void *);
  unsigned char *(*base64)(const char *, size_t *);
  void (*release)(void *);
} decoder;

static void image_backend(void) {
  if (decoder.library) {
    return;
  }
  void *lib = dlopen("libgdk_pixbuf-2.0.so.0", RTLD_NOW | RTLD_LOCAL);
  if (!lib) {
    zx_error("image decoding requires GdkPixbuf: %s", dlerror());
  }
#define IMAGE_SYMBOL(member, name)                                                     \
  decoder.member = dlsym(lib, #name);                                                  \
  if (!decoder.member) {                                                               \
    zx_error("missing image decoder operation: " #name);                               \
  }
  IMAGE_SYMBOL(loader_new, gdk_pixbuf_loader_new_with_mime_type)
  IMAGE_SYMBOL(set_size, gdk_pixbuf_loader_set_size)
  IMAGE_SYMBOL(write, gdk_pixbuf_loader_write)
  IMAGE_SYMBOL(close, gdk_pixbuf_loader_close)
  IMAGE_SYMBOL(pixels, gdk_pixbuf_loader_get_pixbuf)
  IMAGE_SYMBOL(width, gdk_pixbuf_get_width)
  IMAGE_SYMBOL(height, gdk_pixbuf_get_height)
  IMAGE_SYMBOL(channels, gdk_pixbuf_get_n_channels)
  IMAGE_SYMBOL(stride, gdk_pixbuf_get_rowstride)
  IMAGE_SYMBOL(read, gdk_pixbuf_read_pixels)
  IMAGE_SYMBOL(connect, g_signal_connect_data)
  IMAGE_SYMBOL(unref, g_object_unref)
  IMAGE_SYMBOL(base64, g_base64_decode)
  IMAGE_SYMBOL(release, g_free)
#undef IMAGE_SYMBOL
  decoder.library = lib;
}

static int image_dimensions(int w, int h) {
  return w > 0 && h > 0 && w <= 16384 && h <= 16384 && (size_t)w * h <= 16777216;
}

static void image_prepared(void *loader, int w, int h, void *data) {
  if (!image_dimensions(w, h)) {
    *(int *)data = 0;
    decoder.set_size(loader, 1, 1);
  }
}

static ZxValue decode_pixels(ZxRuntime *r, const char *mime, const unsigned char *bytes,
                             size_t length) {
  image_backend();
  void *loader = decoder.loader_new(mime, NULL);
  if (!loader) {
    return zx_void();
  }
  int bounded = 1;
  decoder.connect(loader, "size-prepared", (void (*)(void))image_prepared, &bounded,
                  NULL, 0);
  int read = decoder.write(loader, bytes, length, NULL);
  int closed = decoder.close(loader, NULL);
  void *pixels = decoder.pixels(loader);
  ZxValue image = zx_void();
  if (read && closed && bounded && pixels) {
    int w = decoder.width(pixels), h = decoder.height(pixels),
        channels = decoder.channels(pixels);
    if (image_dimensions(w, h) && (channels == 3 || channels == 4)) {
      image = canvas_new(r, CANVAS_BITMAP, NULL, w, h);
      Canvas *canvas = zx_userdata_data(image, &canvas_class);
      raster.surface_flush(canvas->surface);
      unsigned char *out = raster.image_surface_get_data(canvas->surface);
      int stride = raster.image_surface_get_stride(canvas->surface);
      const unsigned char *src = decoder.read(pixels);
      int pitch = decoder.stride(pixels);
      for (int y = 0; y < h; y++) {
        uint32_t *line = (uint32_t *)(out + (size_t)y * stride);
        for (int x = 0; x < w; x++) {
          const unsigned char *pixel = src + (size_t)y * pitch + x * channels;
          unsigned alpha = channels == 4 ? pixel[3] : 255;
          line[x] = alpha << 24;
          for (int k = 0; k < 3; k++) {
            line[x] |= ((pixel[k] * alpha + 127) / 255) << (16 - k * 8);
          }
        }
      }
      raster.surface_mark_dirty(canvas->surface);
    }
  }
  decoder.unref(loader);
  return image;
}

/* The picture in a Blob, or VALUE itself if that is no Blob. */
static ZxValue blob_pixels(ZxRuntime *r, ZxValue value) {
  BlobData *file = zx_userdata_data(value, &blob_class);
  if (!file) {
    return value;
  }
  char *mime = zx_to_utf8(r, field(r, value, "type"));
  mime[strcspn(mime, ";")] = 0;
  ZxValue image =
      decode_pixels(r, mime, (const unsigned char *)file->bytes, file->size);
  free(mime);
  if (image.type == ZX_VOID) {
    dom_exception(r, "InvalidStateError", "The source image could not be decoded.");
  }
  return image;
}

static ZxValue network_image(ZxRuntime *, const char *);

static ZxValue load_image_url(ZxRuntime *r, const char *url) {
  if (!strncasecmp(url, "http://", 7) || !strncasecmp(url, "https://", 8)) {
    return network_image(r, url);
  }
  if (!strncmp(url, "blob:", 5)) {
    ZxValue blob = lookup_blob(r, url);
    BlobData *data = zx_userdata_data(blob, &blob_class);
    if (!data) {
      return zx_void();
    }
    char *mime = zx_to_utf8(r, field(r, blob, "type"));
    mime[strcspn(mime, ";")] = 0;
    ZxValue image =
        decode_pixels(r, mime, (const unsigned char *)data->bytes, data->size);
    free(mime);
    return image;
  }
  const char *comma = strchr(url, ',');
  if (strncasecmp(url, "data:image/", 11) || !comma) {
    return zx_void();
  }
  const char *type = url + 5;
  size_t length = strcspn(type, ";,");
  char *mime = strndup(type, length);
  char *body = strndup(comma + 1, strcspn(comma + 1, "#"));
  if (!mime || !body) {
    zx_error("out of memory");
  }
  size_t size = decode_percent(body);
  unsigned char *decoded = NULL;
  if (comma - type >= 7 && !strncasecmp(comma - 7, ";base64", 7)) {
    image_backend();
    decoded = decoder.base64(body, &size);
  }
  ZxValue image =
      size ? decode_pixels(r, mime, decoded ? decoded : (unsigned char *)body, size)
           : zx_void();
  if (decoded) {
    decoder.release(decoded);
  }
  free(body);
  free(mime);
  return image;
}

static double image_source_size(ZxRuntime *r, Node *doc, const char *sizes) {
  double viewport = viewport_size(r, doc, 1);
  const char *space = " \t\r\n\f";
  while (sizes && *sizes) {
    size_t n = strcspn(sizes, ",");
    char *item = strndup(sizes, n);
    if (!item) {
      zx_error("out of memory");
    }
    sizes += n + (sizes[n] == ',');
    while (n && strchr(space, item[n - 1])) {
      item[--n] = 0;
    }
    char *number = item + n;
    while (number > item && !strchr(space, number[-1])) {
      number--;
    }
    if (number > item) {
      number[-1] = 0;
    }
    char *unit;
    double size = ascii_strtod(number, &unit);
    int matches = number == item || media_matches(r, doc, item);
    if (!strcasecmp(unit, "vw")) {
      size *= viewport / 100;
    } else if (!strcasecmp(unit, "vh")) {
      size *= viewport_size(r, doc, 0) / 100;
    } else if (!strcasecmp(unit, "em") || !strcasecmp(unit, "rem")) {
      size *= 16;
    } else if (strcasecmp(unit, "px")) {
      matches = 0;
    }
    free(item);
    if (matches && isfinite(size) && size > 0) {
      return size;
    }
  }
  return viewport;
}

typedef struct {
  const char *url;
  size_t length;
  double density;
} ImageCandidate;

/* Pick the smallest density at least as large as the native pixel ratio (1),
 * or the largest undersized source. A comma inside a data URL is URL data. */
static ImageCandidate image_candidates(ZxRuntime *r, Node *doc, Node *source) {
  ImageCandidate best = {0};
  const char *p = attribute(source, "srcset"), *space = " \t\r\n\f";
  int width_set = 0, normal = 0;
  double slot = image_source_size(r, doc, attribute(source, "sizes"));
  while (p && *p) {
    p += strspn(p, " \t\r\n\f,");
    const char *url = p;
    p += strcspn(p, space);
    size_t length = p - url;
    if (!length) {
      break;
    }
    double density = 1;
    if (p[-1] == ',') {
      while (length && url[length - 1] == ',') {
        length--;
      }
    } else {
      p += strspn(p, space);
      const char *desc = p;
      p += strcspn(p, ",");
      if (p > desc) {
        char *unit;
        density = ascii_strtod(desc, &unit);
        if (unit == desc || unit >= p || !isfinite(density) || density <= 0 ||
            unit + 1 + strspn(unit + 1, space) != p) {
          continue;
        }
        if (*unit == 'w' && strspn(desc, "0123456789") == (size_t)(unit - desc) &&
            slot > 0) {
          density /= slot;
          width_set = 1;
        } else if (*unit != 'x') {
          continue;
        }
      }
    }
    normal |= density == 1;
    if (!best.url || (best.density < 1 ? density > best.density
                                       : density >= 1 && density < best.density)) {
      best = (ImageCandidate){url, length, density};
    }
  }
  const char *src = element_in(source, "img") ? attribute(source, "src") : NULL;
  if (src && *src && !width_set && !normal) {
    best = (ImageCandidate){src, strlen(src), 1};
  }
  return best;
}

static ImageCandidate select_image(ZxRuntime *r, Node *node) {
  Node *doc = tree_root(node), *picture = parent(node);
  if (element_in(picture, "picture")) {
    for (Node *child = first(picture); child && child != node; child = next(child)) {
      if (!element_in(child, "source") ||
          !media_matches(r, doc, attribute(child, "media"))) {
        continue;
      }
      const char *type = attribute(child, "type");
      if (type && *type &&
          !token_in("image/svg+xml image/jpeg image/png image/gif image/webp", type)) {
        continue;
      }
      ImageCandidate candidate = image_candidates(r, doc, child);
      if (candidate.url) {
        return candidate;
      }
    }
  }
  return image_candidates(r, doc, node);
}

static ZxValue image_event(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)args;
  (void)count;
  Node *image = unwrap(fn.heap->items[0]);
  if (image->image_url.type == ZX_STRING &&
      image->image_url.heap == fn.heap->items[1].heap) {
    fire_event(r, image, image->canvas.type == ZX_VOID ? "onerror" : "onload", 0, 0);
  }
  return zx_void();
}

static ZxValue image_bitmap(ZxRuntime *r, Node *image) {
  ImageCandidate candidate = select_image(r, image);
  if (!candidate.url) {
    image->image_url = image->canvas = zx_void();
    return zx_void();
  }
  ZxValue url = zx_utf8_bytes(r, candidate.url, candidate.length);
  image->image_density = candidate.density;
  if (image->image_url.type == ZX_STRING && zx_same_value(image->image_url, url)) {
    return image->canvas;
  }
  char *text = zx_to_utf8(r, url);
  image->image_pending = 1;
  image->canvas = load_image_url(r, text);
  image->image_pending = 0;
  free(text);
  image->image_url = url;
  ZxValue captures[] = {image->self, url};
  queue_task(r, zx_native_closure(r, image_event, captures, 2), zx_array(r, NULL, 0), 0,
             0, 0);
  return image->canvas;
}

static void update_images(ZxRuntime *r, Node *root) {
  for (Node *n = root; n; n = following(root, n)) {
    if (element_in(n, "img")) {
      image_bitmap(r, n);
    }
  }
}

static void image_attribute_changed(ZxRuntime *r, Node *node, const char *key) {
  if (element_in(node, "img source") && token_in("sizes media type src srcset", key)) {
    if (element_in(node, "img")) {
      image_bitmap(r, node);
    } else if (element_in(parent(node), "picture")) {
      update_images(r, parent(node));
    }
  } else if (element_in(node, "iframe") && node->content.type == ZX_USERDATA &&
             token_in("width height", key)) {
    update_images(r, unwrap(node->content));
  }
}

static ZxValue decode_image(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)args;
  (void)count;
  ZxValue promise = zx_promise_new(r);
  if (image_bitmap(r, unwrap(fn.heap->items[0])).type != ZX_VOID) {
    return zx_promise_resolve(r, promise, zx_void());
  }
  return zx_promise_reject(
      r, promise, dom_error(r, "EncodingError", "The image could not be decoded"));
}

/* The width and height that the picture of NODE has by itself, or 0. */
static void image_size(ZxRuntime *r, Node *node, double size[2]) {
  (void)r;
  Canvas *image =
      node->image_pending ? NULL : zx_userdata_data(node->canvas, &canvas_class);
  size[0] = image ? floor(image->width / node->image_density) : 0;
  size[1] = image ? floor(image->height / node->image_density) : 0;
}

static ZxValue read_image(ZxRuntime *r, Node *node, const char *name) {
  if (!strcmp(name, "x") || !strcmp(name, "y")) {
    page_open();
    const LayoutBox *box = layout(r, node);
    double at = box ? (*name == 'x' ? box->x : box->y) : 0;
    page_close();
    return zx_number(round(at));
  }
  if (!strcmp(name, "decode")) {
    return zx_native_closure(r, decode_image, &node->self, 1);
  }
  Canvas *image = zx_userdata_data(image_bitmap(r, node), &canvas_class);
  if (!strcmp(name, "currentSrc")) {
    return node->image_url.type == ZX_STRING ? node->image_url : zx_utf8(r, "");
  }
  if (!strcmp(name, "complete")) {
    /* The data and blob transports finish decoding (or fail) synchronously. */
    return zx_boolean(!node->image_pending);
  }
  int width = !strcmp(name, "naturalWidth") || !strcmp(name, "width");
  double intrinsic =
      image ? floor((width ? image->width : image->height) / node->image_density) : 0;
  if (!strcmp(name, "width") || !strcmp(name, "height")) {
    return zx_number(fmax(0, number_attr(node, name, intrinsic)));
  }
  return zx_number(intrinsic);
}

static ZxValue image_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)fn;
  Node *node = create_element(r, zx_utf8(r, "img"));
  const char *dimensions[] = {"width", "height"};
  for (size_t i = 0; i < count && i < 2; i++) {
    if (args[i].type != ZX_VOID) {
      write_attribute(r, node, dimensions[i], zx_text(r, args[i]), 0);
    }
  }
  return node->self;
}
