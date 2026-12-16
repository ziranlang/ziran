#include "images.h"
#include "../../ui/layout/images.h"
#include "image_mask.h"
#include "gradient.h"
#include <cairo/cairo-xlib-xrender.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xrender.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <png.h>
#include <webp/decode.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Encoded resources belong to the program; decoded server images belong to
 * this display. A source sheet is decoded once, regardless of its crops. */
typedef struct Image {
  const unsigned char *bytes;
  Picture picture;
  Pixmap pixmap;
  int w, h, resource, paged, displayed;
  int original_w, original_h, edge;
  struct Image *next;
} Image;

static Image *images;
static Image *dynamic_images;
static Picture destination;
static Drawable destination_drawable;
static void prune(Display *, const App *);
static int prepare_page(Display *, Window);
static AppImage pending[MAX_IMAGE];
static int pending_count;

static int measure(const AppImage *, int *, int *);

void x11_images_prepare(void) {
  layout_image_measure_host(measure);
  x11_image_host(x11_image_draw, prune, prepare_page, x11_images_close);
}

static _Noreturn void fail(const char *message) {
  fprintf(stderr, "x11 image: %s\n", message);
  exit(1);
}

static int dimensions(unsigned w, unsigned h) {
  return w && h && w <= 16384 && h <= 16384 && (uint64_t)w * h <= 16777216;
}

static void sized(GdkPixbufLoader *loader, int w, int h, void *data) {
  if (!dimensions((unsigned)w, (unsigned)h)) {
    *(int *)data = 0;
    gdk_pixbuf_loader_set_size(loader, 1, 1);
  }
}

static unsigned char *load_gdk(const AppImage *source, int *w, int *h) {
  GdkPixbufLoader *loader = gdk_pixbuf_loader_new_with_mime_type(source->mime, NULL);
  if (!loader) {
    return NULL;
  }
  int bounded = 1;
  g_signal_connect(loader, "size-prepared", G_CALLBACK(sized), &bounded);
  int read = gdk_pixbuf_loader_write(loader, source->bytes, source->length, NULL);
  int closed = gdk_pixbuf_loader_close(loader, NULL);
  GdkPixbuf *pixels = gdk_pixbuf_loader_get_pixbuf(loader);
  unsigned char *rgba = NULL;
  if (read && closed && bounded && pixels) {
    *w = gdk_pixbuf_get_width(pixels);
    *h = gdk_pixbuf_get_height(pixels);
    int channels = gdk_pixbuf_get_n_channels(pixels);
    if (dimensions((unsigned)*w, (unsigned)*h) && (channels == 3 || channels == 4)) {
      rgba = malloc((size_t)*w * *h * 4);
      if (rgba) {
        int stride = gdk_pixbuf_get_rowstride(pixels);
        const unsigned char *bytes = gdk_pixbuf_read_pixels(pixels);
        for (int y = 0; y < *h; y++) {
          for (int x = 0; x < *w; x++) {
            const unsigned char *pixel = bytes + (size_t)y * stride + x * channels;
            unsigned char *dst = rgba + ((size_t)y * *w + x) * 4;
            memcpy(dst, pixel, 3);
            dst[3] = channels == 4 ? pixel[3] : 255;
          }
        }
      }
    }
  }
  g_object_unref(loader);
  return rgba;
}

/* Optional format modules register decoders here, such as modules/avif. */
static struct {
  const char *mime;
  X11ImageDecoder decode;
} decoders[8];

static int decoder_count;

void x11_image_decoder(const char *mime, X11ImageDecoder decode) {
  for (int i = 0; i < decoder_count; i++) {
    if (!strcmp(decoders[i].mime, mime)) {
      decoders[i].decode = decode;
      return;
    }
  }
  if (decoder_count == (int)(sizeof decoders / sizeof *decoders)) {
    fail("too many image decoders");
  }
  decoders[decoder_count].mime = mime;
  decoders[decoder_count++].decode = decode;
}

/* Raw straight RGBA from a module canvas: little-endian dimensions, then pixels. */
static int rgba_dimensions(const AppImage *source, int *w, int *h) {
  if (source->length < 8) {
    return 0;
  }
  const unsigned char *b = source->bytes;
  unsigned width = b[0] | b[1] << 8 | b[2] << 16 | (unsigned)b[3] << 24;
  unsigned height = b[4] | b[5] << 8 | b[6] << 16 | (unsigned)b[7] << 24;
  if (!dimensions(width, height) || source->length - 8 != (size_t)width * height * 4) {
    return 0;
  }
  *w = (int)width;
  *h = (int)height;
  return 1;
}

static unsigned char *decode_rgba(const AppImage *source, int *w, int *h) {
  if (!rgba_dimensions(source, w, h)) {
    return NULL;
  }
  unsigned char *rgba = malloc(source->length - 8);
  if (rgba) {
    memcpy(rgba, source->bytes + 8, source->length - 8);
  }
  return rgba;
}

static unsigned char *decode(const AppImage *source, int *w, int *h) {
  if (!strcmp(source->mime, "image/x-ziran-rgba")) {
    return decode_rgba(source, w, h);
  }
  if (!strcmp(source->mime, "image/png")) {
    png_image png = {.version = PNG_IMAGE_VERSION};
    if (!png_image_begin_read_from_memory(&png, source->bytes, source->length)) {
      return NULL;
    }
    png.format = PNG_FORMAT_RGBA;
    unsigned char *rgba =
        dimensions(png.width, png.height) ? malloc(PNG_IMAGE_SIZE(png)) : NULL;
    if (rgba && !png_image_finish_read(&png, NULL, rgba, 0, NULL)) {
      free(rgba);
      rgba = NULL;
    }
    *w = (int)png.width;
    *h = (int)png.height;
    png_image_free(&png);
    return rgba;
  }
  if (!strcmp(source->mime, "image/webp")) {
    if (!WebPGetInfo(source->bytes, source->length, w, h) ||
        !dimensions((unsigned)*w, (unsigned)*h)) {
      return NULL;
    }
    size_t size = (size_t)*w * *h * 4;
    unsigned char *rgba = malloc(size);
    if (rgba &&
        !WebPDecodeRGBAInto(source->bytes, source->length, rgba, size, *w * 4)) {
      free(rgba);
      return NULL;
    }
    return rgba;
  }
  for (int i = 0; i < decoder_count; i++) {
    if (!strcmp(source->mime, decoders[i].mime)) {
      unsigned char *rgba = decoders[i].decode(source, w, h);
      return rgba && dimensions((unsigned)*w, (unsigned)*h) ? rgba : (free(rgba), NULL);
    }
  }
  if (!strcmp(source->mime, "image/svg+xml") || !strcmp(source->mime, "image/jpeg") ||
      !strcmp(source->mime, "image/gif") || source->resource < 0) {
    return load_gdk(source, w, h);
  }
  return NULL;
}

/* Source metadata is independent of display-size rasterization. Keep it across
 * rebuilt UI trees; never rasterize an SVG or decode a bitmap every frame just
 * to obtain its natural aspect ratio. Provider handles distinguish reused bytes. */
typedef struct {
  const unsigned char *bytes;
  size_t length;
  int resource, w, h;
  char mime[64];
} ImageMetadata;

static ImageMetadata metadata[MAX_IMAGE];
static unsigned metadata_next;

static void metadata_sized(GdkPixbufLoader *loader, int w, int h, void *data) {
  ImageMetadata *entry = data;
  if (dimensions((unsigned)w, (unsigned)h)) {
    entry->w = w;
    entry->h = h;
  }
  gdk_pixbuf_loader_set_size(loader, 1, 1);
}

static int measure(const AppImage *source, int *w, int *h) {
  if (!source->bytes || !source->length || !source->mime) {
    return 0;
  }
  ImageMetadata *entry = NULL;
  for (unsigned i = 0; i < MAX_IMAGE; i++) {
    ImageMetadata *candidate = &metadata[i];
    if (candidate->bytes == source->bytes && candidate->length == source->length &&
        candidate->resource == source->resource &&
        !strcmp(candidate->mime, source->mime)) {
      entry = candidate;
      break;
    }
  }
  if (!entry) {
    entry = &metadata[metadata_next++ % MAX_IMAGE];
    *entry = (ImageMetadata){
        .bytes = source->bytes, .length = source->length, .resource = source->resource};
    snprintf(entry->mime, sizeof entry->mime, "%s", source->mime);
    if (!strcmp(source->mime, "image/png")) {
      png_image png = {.version = PNG_IMAGE_VERSION};
      if (png_image_begin_read_from_memory(&png, source->bytes, source->length) &&
          dimensions(png.width, png.height)) {
        entry->w = (int)png.width;
        entry->h = (int)png.height;
      }
      png_image_free(&png);
    } else if (!strcmp(source->mime, "image/webp")) {
      int width = 0, height = 0;
      if (WebPGetInfo(source->bytes, source->length, &width, &height) &&
          dimensions((unsigned)width, (unsigned)height)) {
        entry->w = width;
        entry->h = height;
      }
    } else if (!strcmp(source->mime, "image/x-ziran-rgba")) {
      rgba_dimensions(source, &entry->w, &entry->h);
    } else {
      GdkPixbufLoader *loader =
          gdk_pixbuf_loader_new_with_mime_type(source->mime, NULL);
      if (loader) {
        g_signal_connect(loader, "size-prepared", G_CALLBACK(metadata_sized), entry);
        int read = gdk_pixbuf_loader_write(loader, source->bytes, source->length, NULL);
        int closed = gdk_pixbuf_loader_close(loader, NULL);
        if (!read || !closed) {
          entry->w = entry->h = 0;
        }
        g_object_unref(loader);
      } else {
        /* Optional format decoders retain ownership of their format. */
        unsigned char *rgba = decode(source, &entry->w, &entry->h);
        free(rgba);
      }
    }
  }
  *w = entry->w;
  *h = entry->h;
  return *w > 0 && *h > 0;
}

unsigned char *x11_image_pixels(const AppImage *source, int *w, int *h) {
  return decode(source, w, h);
}

static uint32_t premultiplied_pixel(const unsigned char *p) {
  unsigned a = p[3];
  return (a << 24) | (((p[0] * a + 127) / 255) << 16) |
         (((p[1] * a + 127) / 255) << 8) | ((p[2] * a + 127) / 255);
}

static void drop(Display *d, Image *image) {
  XRenderFreePicture(d, image->picture);
  XFreePixmap(d, image->pixmap);
  free(image);
}

/* Render whole pages near their actual size. Shared 128-pixel buckets keep
 * resizes from creating a pixmap per pixel and leave room for other pages in
 * the same cache. Sprite-sheet coordinates always refer to original pixels. */
static int raster_edge(const AppImage *source, int w, int h) {
  if (source->sx || source->sy || source->sw || source->sh || source->w <= 0 ||
      source->h <= 0 || source->w >= w || source->h >= h) {
    return 0;
  }
  int longest = w > h ? w : h;
  if (app_page_image(source)) {
    int horizontal = (source->w * longest + w - 1) / w;
    int vertical = (source->h * longest + h - 1) / h;
    int edge = ((horizontal > vertical ? horizontal : vertical) + 127) & ~127;
    return edge < longest ? edge : 0;
  }
  /* HTML uses whole powers of two to prefilter bilinear sampling. */
  int scale = 1;
  if (source->html) {
    while (w / (scale * 2) >= source->w && h / (scale * 2) >= source->h) {
      scale *= 2;
    }
  }
  return scale > 1 ? (longest + scale / 2) / scale : 0;
}

static int matches(const Image *image, const AppImage *source) {
  return image->bytes == source->bytes &&
         image->edge == raster_edge(source, image->original_w, image->original_h);
}

static int scene_has_image(const App *app, const Image *image) {
  for (int i = 0; i < app->nimage; i++) {
    AppImage source = app->image[i];
    if (source.resource == image->resource && app_load_image(&source) &&
        (image->resource < 0 || matches(image, &source))) {
      return 1;
    }
  }
  return 0;
}

static void prune(Display *d, const App *app) {
  pending_count = 0;
  if (!app->pan) {
    // Keep recently drawn packaged pages on the server. Leaving a paged view
    // for another screen puts all of its layers outside the scene at once:
    // eight three-layer pages at a 768-pixel edge need 28 MiB, and decoding
    // them again took more than half the time of a return to that view.
    // Limit X resources for tiny pages too.
    size_t remaining = 64 * 1024 * 1024;
    int slots = 48;
    Image **cached = &images;
    while (*cached) {
      Image *image = *cached;
      if (image->paged && !scene_has_image(app, image)) {
        size_t bytes = (size_t)image->w * image->h * 4;
        if (!image->displayed || !slots || bytes > remaining) {
          *cached = image->next;
          drop(d, image);
          continue;
        }
        remaining -= bytes;
        slots--;
      }
      cached = &image->next;
    }
    for (int i = 0; i < app->nimage; i++) {
      const AppImage *image = &app->image[i];
      if (!app_page_image(image)) {
        continue;
      }
      Image *found = images;
      while (found && !matches(found, image)) {
        found = found->next;
      }
      if (!found) {
        pending[pending_count++] = *image;
      }
    }
  }
  Image **next = &dynamic_images;
  while (*next) {
    Image *image = *next;
    if (scene_has_image(app, image)) {
      next = &image->next;
    } else {
      *next = image->next;
      drop(d, image);
    }
  }
}

static unsigned char *thumbnail(unsigned char *rgba, int *w, int *h, int edge) {
  int longest = *w > *h ? *w : *h;
  if (edge <= 0 || longest <= edge) {
    return rgba;
  }
  int width = (*w * edge + longest / 2) / longest;
  int height = (*h * edge + longest / 2) / longest;
  width = width > 0 ? width : 1;
  height = height > 0 ? height : 1;
  GdkPixbuf *original = gdk_pixbuf_new_from_data(rgba, GDK_COLORSPACE_RGB, 1, 8, *w, *h,
                                                 *w * 4, NULL, NULL);
  GdkPixbuf *scaled =
      original ? gdk_pixbuf_scale_simple(original, width, height, GDK_INTERP_BILINEAR)
               : NULL;
  if (original) {
    g_object_unref(original);
  }
  free(rgba);
  if (!scaled) {
    return NULL;
  }
  unsigned char *pixels = malloc((size_t)width * height * 4);
  if (pixels) {
    const unsigned char *bytes = gdk_pixbuf_read_pixels(scaled);
    int stride = gdk_pixbuf_get_rowstride(scaled);
    for (int y = 0; y < height; y++) {
      memcpy(pixels + (size_t)y * width * 4, bytes + (size_t)y * stride,
             (size_t)width * 4);
    }
    *w = width;
    *h = height;
  }
  g_object_unref(scaled);
  return pixels;
}

static Image *load(Display *d, Window win, const AppImage *source) {
  int dynamic = source->resource < 0;
  Image **cache = dynamic ? &dynamic_images : &images;
  for (Image **slot = cache; *slot; slot = &(*slot)->next) {
    Image *image = *slot;
    if (dynamic ? image->resource == source->resource : matches(image, source)) {
      if (image->paged && !dynamic && slot != cache) {
        *slot = image->next;
        image->next = *cache;
        *cache = image;
      }
      return image;
    }
  }
  int w = 0, h = 0;
  unsigned char *rgba = decode(source, &w, &h);
  int original_w = w, original_h = h, edge = rgba ? raster_edge(source, w, h) : 0;
  if (edge) {
    rgba = thumbnail(rgba, &w, &h, edge);
  }
  if (rgba && source->decode_edge > 0) {
    rgba = thumbnail(rgba, &w, &h, source->decode_edge);
  }
  if (!rgba) {
    if (dynamic) {
      return NULL;
    }
    fail("cannot decode imported image resource");
  }
  Image *image = calloc(1, sizeof *image);
  if (!image) {
    free(rgba);
    if (dynamic) {
      return NULL;
    }
    fail("out of memory");
  }
  image->original_w = original_w;
  image->original_h = original_h;
  image->edge = edge;
  image->bytes = source->bytes;
  image->resource = source->resource;
  image->paged = source->paged;
  image->w = w;
  image->h = h;
  XImage *pixels = XCreateImage(d, DefaultVisual(d, DefaultScreen(d)), 32, ZPixmap, 0,
                                NULL, (unsigned)w, (unsigned)h, 32, 0);
  // The decoded allocation already has one RGBA word per pixel. Reuse it
  // when the server's row layout matches, with XDestroyImage owning it.
  const uint16_t one = 1;
  int order = *(const unsigned char *)&one ? LSBFirst : MSBFirst;
  int packed = pixels && pixels->bits_per_pixel == 32 && pixels->byte_order == order &&
               pixels->bytes_per_line == w * 4;
  if (pixels) {
    pixels->data =
        packed ? (char *)rgba : calloc((size_t)pixels->bytes_per_line, (size_t)h);
  }
  if (!pixels || !pixels->data) {
    if (pixels) {
      XDestroyImage(pixels);
    }
    free(rgba);
    free(image);
    if (dynamic) {
      return NULL;
    }
    fail("cannot allocate X image");
  }
  image->pixmap = XCreatePixmap(d, win, (unsigned)w, (unsigned)h, 32);
  if (packed) {
    // XRender expects premultiplied ARGB. Convert in place, without calling
    // the XImage pixel writer for each pixel of each live frame.
    size_t length = (size_t)w * h * 4;
    for (size_t i = 0; i < length; i += 4) {
      unsigned char *p = rgba + i;
      uint32_t pixel = premultiplied_pixel(p);
      memcpy(p, &pixel, sizeof pixel);
    }
  } else {
    for (int y = 0; y < h; y++) {
      for (int x = 0; x < w; x++) {
        const unsigned char *p = rgba + ((size_t)y * w + x) * 4;
        XPutPixel(pixels, x, y, premultiplied_pixel(p));
      }
    }
    free(rgba);
  }
  GC gc = XCreateGC(d, image->pixmap, 0, NULL);
  XPutImage(d, image->pixmap, gc, pixels, 0, 0, 0, 0, (unsigned)w, (unsigned)h);
  XFreeGC(d, gc);
  XDestroyImage(pixels);
  image->picture = XRenderCreatePicture(
      d, image->pixmap, XRenderFindStandardFormat(d, PictStandardARGB32), 0, NULL);
  image->next = *cache;
  *cache = image;
  return image;
}

static int prepare_page(Display *d, Window win) {
  if (!pending_count) {
    return 0;
  }
  load(d, win, &pending[--pending_count]);
  return 1;
}

void x11_image_draw(Display *d, Drawable win, const AppImage *source,
                    const AppClip *clip, cairo_t *draw) {
  AppImage resolved = *source;
  if (!app_load_image(&resolved)) {
    return;
  }
  source = &resolved;
  Image *image = load(d, win, source);
  app_image_result(source, image != NULL);
  if (!image) {
    return;
  }
  // Speculative neighbours and live provider images cannot displace artwork
  // the user actually saw when a carousel unmounts.
  if (app_page_image(source)) {
    image->displayed = 1;
  }
  int sw = source->sw ? source->sw : image->w;
  int sh = source->sh ? source->sh : image->h;
  if (source->sx < 0 || source->sy < 0 || sw <= 0 || sh <= 0 ||
      sw > image->w - source->sx || sh > image->h - source->sy) {
    fail("source rectangle exceeds image");
  }
  if (source->w <= 0 || source->h <= 0) {
    return;
  }
  double sx = resolved.sx, sy = resolved.sy, width = sw, height = sh;
  if (source->object_fit == OBJECT_COVER) {
    /* The object may land between source pixels. Keep the crop fractional
     * through XRender's transform to avoid a one-pixel jump on resize. */
    if ((int64_t)resolved.w * sh > (int64_t)resolved.h * sw) {
      height = (double)resolved.h * sw / resolved.w;
      sy += (sh - height) * resolved.object_y / 100;
    } else {
      width = (double)resolved.w * sh / resolved.h;
      sx += (sw - width) * resolved.object_x / 100;
    }
  } else if (source->object_fit == OBJECT_CONTAIN || source->resource < 0) {
    int x = source->object_fit == OBJECT_CONTAIN ? resolved.object_x : 50;
    int y = source->object_fit == OBJECT_CONTAIN ? resolved.object_y : 50;
    if ((int64_t)resolved.w * sh > (int64_t)resolved.h * sw) {
      int width = (int)((int64_t)resolved.h * sw / sh);
      resolved.x += (int64_t)(resolved.w - width) * x / 100;
      resolved.w = width > 0 ? width : 1;
    } else {
      int height = (int)((int64_t)resolved.w * sh / sw);
      resolved.y += (int64_t)(resolved.h - height) * y / 100;
      resolved.h = height > 0 ? height : 1;
    }
  }
  if (draw) {
    /* Sample the cached premultiplied pixmap through the current CSS matrix.
     * The destination path supplies coverage, including rounded corners. */
    cairo_surface_t *surface = cairo_xlib_surface_create_with_xrender_format(
        d, image->pixmap, DefaultScreenOfDisplay(d),
        XRenderFindStandardFormat(d, PictStandardARGB32), image->w, image->h);
    x11_round_path(draw, source->x, source->y, source->w, source->h, source->radius);
    cairo_clip(draw);
    cairo_translate(draw, source->x, source->y);
    cairo_scale(draw, source->w / width, source->h / height);
    cairo_pattern_t *pattern = cairo_pattern_create_for_surface(surface);
    cairo_matrix_t crop;
    cairo_matrix_init_translate(&crop, sx, sy);
    cairo_pattern_set_matrix(pattern, &crop);
    cairo_pattern_set_extend(pattern, CAIRO_EXTEND_PAD);
    cairo_pattern_set_filter(pattern, CAIRO_FILTER_BILINEAR);
    if (source->tinted) {
      cairo_set_source_rgb(draw, ((source->tint >> 16) & 255) / 255.0,
                           ((source->tint >> 8) & 255) / 255.0,
                           (source->tint & 255) / 255.0);
      cairo_mask(draw, pattern);
    } else {
      cairo_set_source(draw, pattern);
      cairo_paint(draw);
    }
    cairo_pattern_destroy(pattern);
    cairo_surface_destroy(surface);
    return;
  }
  if (destination_drawable != win) {
    if (destination) {
      XRenderFreePicture(d, destination);
    }
    destination = XRenderCreatePicture(
        d, win, XRenderFindVisualFormat(d, DefaultVisual(d, DefaultScreen(d))), 0,
        NULL);
    destination_drawable = win;
  }
  XRectangle rectangle = {clip->x, clip->y, (unsigned short)clip->w,
                          (unsigned short)clip->h};
  XRenderSetPictureClipRectangles(d, destination, 0, 0, &rectangle, 1);
  Picture rounded = x11_image_mask(d, win, source->w, source->h, source->radius);
  XTransform transform = {{{XDoubleToFixed(width / source->w), 0, XDoubleToFixed(sx)},
                           {0, XDoubleToFixed(height / source->h), XDoubleToFixed(sy)},
                           {0, 0, XDoubleToFixed(1)}}};
  XRenderSetPictureTransform(d, image->picture, &transform);
  XRenderSetPictureFilter(d, image->picture, FilterBilinear, NULL, 0);
  if (source->tinted) {
    XRenderColor color = {.red = (unsigned short)(((source->tint >> 16) & 255) * 257),
                          .green = (unsigned short)(((source->tint >> 8) & 255) * 257),
                          .blue = (unsigned short)((source->tint & 255) * 257),
                          .alpha = 65535};
    Picture solid = XRenderCreateSolidFill(d, &color);
    if (rounded) {
      Pixmap pixels =
          XCreatePixmap(d, win, (unsigned)source->w, (unsigned)source->h, 32);
      Picture tinted = XRenderCreatePicture(
          d, pixels, XRenderFindStandardFormat(d, PictStandardARGB32), 0, NULL);
      XRenderComposite(d, PictOpSrc, solid, image->picture, tinted, 0, 0, 0, 0, 0, 0,
                       (unsigned)source->w, (unsigned)source->h);
      XRenderComposite(d, PictOpOver, tinted, rounded, destination, 0, 0, 0, 0,
                       source->x, source->y, (unsigned)source->w, (unsigned)source->h);
      XRenderFreePicture(d, tinted);
      XFreePixmap(d, pixels);
    } else {
      XRenderComposite(d, PictOpOver, solid, image->picture, destination, 0, 0, 0, 0,
                       source->x, source->y, (unsigned)source->w, (unsigned)source->h);
    }
    XRenderFreePicture(d, solid);
  } else {
    XRenderComposite(d, PictOpOver, image->picture, rounded, destination, 0, 0, 0, 0,
                     source->x, source->y, (unsigned)source->w, (unsigned)source->h);
  }
}

void x11_images_close(Display *d) {
  memset(metadata, 0, sizeof metadata);
  metadata_next = 0;
  pending_count = 0;
  x11_image_masks_close(d);
  while (images) {
    Image *next = images->next;
    drop(d, images);
    images = next;
  }
  while (dynamic_images) {
    Image *next = dynamic_images->next;
    drop(d, dynamic_images);
    dynamic_images = next;
  }
  if (destination) {
    XRenderFreePicture(d, destination);
  }
  destination = 0;
  destination_drawable = 0;
}
