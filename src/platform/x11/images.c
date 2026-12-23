#include "images.h"
#include "gpu_view.h"
#include "../../runtime/threading.h"
#include "../../ui/layout/images.h"
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <png.h>
#include <webp/decode.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <unistd.h>

/* Encoded resources belong to the program; decoded images belong to this
 * cache and the scenes that retain them. A source sheet is decoded once,
 * regardless of its crops. Only images near the visible part keep their pixels,
 * which lie in a texture once drawn; the others are decoded again on their way back. */
typedef struct Image {
  const unsigned char *bytes;
  GpuImage *pixels, *mask;
  int w, h, resource, paged, displayed, failed;
  int original_w, original_h, edge;
  unsigned pass;  /* the scene that showed it last */
  float distance; /* there, from the visible part in windows */
  struct Image *next;
} Image;

/* In windows: decode images this near ahead of time, and drop them beyond. */
static const float AHEAD = 1, BEYOND = 1.5f;

static Image *images;
static Image *dynamic_images;
static void prune(const App *);
static int prepare_page(void);
static AppImage pending[MAX_IMAGE];
static int pending_count;
static unsigned scene_count;
static unsigned pass = 1;
static int pass_images; /* this pass has shown images */

static int measure(const AppImage *, int *, int *);

typedef struct Job {
  AppImage source;
  char mime[64];
  unsigned char *copy; /* encoded bytes that may go before the worker reads them */
  GpuImage *pixels;
  int w, h, original_w, original_h, edge, failed;
  int awaited; /* the scene changes when it is done */
  struct Job *next;
} Job;

static struct {
  ZxExecutor *pool;
  int wake;
  pthread_mutex_t lock;
  Job *done;
  Job *running;
  int refused; /* the queue was full */
} decoder = {.wake = -1, .lock = PTHREAD_MUTEX_INITIALIZER};

static int collect(void);
static int wake_descriptor(void);

void x11_images_prepare(void) {
  layout_image_measure_host(measure);
  x11_image_host(x11_image_capture, prune, prepare_page, x11_images_close,
                 wake_descriptor, collect);
}

static _Noreturn void fail(const char *message) {
  fprintf(stderr, "x11 image: %s\n", message);
  x11_gpu_exit();
}

static int dimensions(unsigned w, unsigned h) {
  return w && h && w <= 16384 && h <= 16384 && (uint64_t)w * h <= 16777216;
}

static int raster_edge(const AppImage *, int, int);

/* The size of an image whose longer side is at most EDGE, if that isn't 0. */
static void limited(int *w, int *h, int edge) {
  int longest = *w > *h ? *w : *h;
  if (edge <= 0 || longest <= edge) {
    return;
  }
  *w = (*w * edge + longest / 2) / longest;
  *h = (*h * edge + longest / 2) / longest;
  *w = *w > 0 ? *w : 1;
  *h = *h > 0 ? *h : 1;
}

typedef struct {
  const AppImage *source;
  int w, h; /* of the encoded image, or 0 for one that is too large */
  int reduce;
} Loading;

static void sized(GdkPixbufLoader *loader, int w, int h, void *data) {
  Loading *loading = data;
  if (!dimensions((unsigned)w, (unsigned)h)) {
    gdk_pixbuf_loader_set_size(loader, 1, 1);
    return;
  }
  loading->w = w;
  loading->h = h;
  /* A JPEG image can be decoded smaller for a fraction of the time and memory. */
  if (loading->reduce && !strcmp(loading->source->mime, "image/jpeg")) {
    limited(&w, &h, loading->source->decode_edge);
    limited(&w, &h, raster_edge(loading->source, w, h));
    if (w != loading->w) {
      gdk_pixbuf_loader_set_size(loader, w, h);
    }
  }
}

/* With WHOLE, which gets the size of the encoded image, the result may already be as
 * small as the source is shown. */
static unsigned char *load_gdk(const AppImage *source, int *w, int *h, int whole[2]) {
  GdkPixbufLoader *loader = gdk_pixbuf_loader_new_with_mime_type(source->mime, NULL);
  if (!loader) {
    return NULL;
  }
  Loading loading = {.source = source, .reduce = whole != NULL};
  g_signal_connect(loader, "size-prepared", G_CALLBACK(sized), &loading);
  int read = gdk_pixbuf_loader_write(loader, source->bytes, source->length, NULL);
  int closed = gdk_pixbuf_loader_close(loader, NULL);
  GdkPixbuf *pixels = gdk_pixbuf_loader_get_pixbuf(loader);
  unsigned char *rgba = NULL;
  if (read && closed && loading.w && pixels) {
    if (whole) {
      whole[0] = loading.w;
      whole[1] = loading.h;
    }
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

static unsigned char *decode(const AppImage *source, int *w, int *h, int whole[2]) {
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
    return load_gdk(source, w, h, whole);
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

enum { METADATA = 512 };

static ImageMetadata metadata[METADATA];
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
  for (unsigned i = 0; i < METADATA; i++) {
    ImageMetadata *candidate = &metadata[i];
    if (candidate->bytes == source->bytes && candidate->length == source->length &&
        candidate->resource == source->resource &&
        !strcmp(candidate->mime, source->mime)) {
      entry = candidate;
      break;
    }
  }
  if (!entry) {
    entry = &metadata[metadata_next++ % METADATA];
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
        unsigned char *rgba = decode(source, &entry->w, &entry->h, NULL);
        free(rgba);
      }
    }
  }
  *w = entry->w;
  *h = entry->h;
  return *w > 0 && *h > 0;
}

unsigned char *x11_image_pixels(const AppImage *source, int *w, int *h) {
  return decode(source, w, h, NULL);
}

/* The picture with the pixels it covers, for whoever chooses how large to decode it.
 * Only the UI thread knows the display's scale. ZOOM is that of the views around it. */
static AppImage on_display(const AppImage *source, float zoom) {
  AppImage image = *source;
  float scale = x11_gpu_scale() * (app_page_image(source) ? 1 : fmaxf(1, zoom));
  image.w = (int)ceilf(image.w * scale);
  image.h = (int)ceilf(image.h * scale);
  return image;
}

static int cropped(const AppImage *source) {
  return source->sx || source->sy || source->sw || source->sh;
}

/* The longer side to decode an image of W by H pixels with, or 0 for all of it.
 * Sprite-sheet coordinates always refer to original pixels. */
static int raster_edge(const AppImage *source, int w, int h) {
  if (cropped(source) || source->w <= 0 || source->h <= 0) {
    return 0;
  }
  int longest = w > h ? w : h;
  /* Render whole pages near their actual size. Shared 128-pixel buckets keep resizes
   * from creating a pixmap per pixel and leave room for other pages in the cache. */
  if (app_page_image(source)) {
    if (source->w >= w || source->h >= h) {
      return 0;
    }
    int horizontal = (source->w * longest + w - 1) / w;
    int vertical = (source->h * longest + h - 1) / h;
    int edge = ((horizontal > vertical ? horizontal : vertical) + 127) & ~127;
    return edge < longest ? edge : 0;
  }
  /* A mask is drawn with the pixels of its source, and a canvas changes too often. */
  if ((source->tinted && !source->html) ||
      !strcmp(source->mime, "image/x-ziran-rgba")) {
    return 0;
  }
  /* The others lose half their size as long as what is shown keeps all of its pixels.
   * Whole powers of two also prefilter bilinear sampling. */
  int whole = source->object_fit == OBJECT_CONTAIN ||
              (source->resource < 0 && source->object_fit != OBJECT_COVER);
  int scale = 1;
  for (;;) {
    int wide = w / (scale * 2) >= source->w, high = h / (scale * 2) >= source->h;
    if (whole ? !wide && !high : !wide || !high) {
      return scale > 1 ? (longest + scale / 2) / scale : 0;
    }
    scale *= 2;
  }
}

static int wanted_edge(const Image *image, const AppImage *source) {
  return raster_edge(source, image->original_w, image->original_h);
}

static int matches(const Image *image, const AppImage *source) {
  return image->bytes == source->bytes && image->edge == wanted_edge(image, source);
}

/* Whether decoding SOURCE again would show more. */
static int detailed(const Image *image, const AppImage *source) {
  int edge = image->edge ? wanted_edge(image, source) : 0;
  return !image->edge || (edge && edge <= image->edge);
}

static int scene_has_image(const App *app, const Image *image) {
  for (int i = 0; i < app->nimage; i++) {
    AppImage source = on_display(&app->image[i], 1);
    if (source.resource == image->resource && app_load_image(&source) &&
        (image->resource < 0 || matches(image, &source))) {
      return 1;
    }
  }
  return 0;
}

static void drop_pixels(Image *image) {
  gpu_image_release(image->pixels);
  gpu_image_release(image->mask);
  image->pixels = image->mask = NULL;
}

static void drop(Image *image) {
  drop_pixels(image);
  free(image);
}

/* Page images have a cache of their own size below. */
static void drop_far(Image *list) {
  for (Image *image = list; image; image = image->next) {
    if (image->pass == pass && image->distance > BEYOND &&
        (image->resource < 0 || !image->paged)) {
      drop_pixels(image);
    }
  }
}

static void prune(const App *app) {
  /* platform_redraw starts each scene here, before capturing visible images. */
  if (scene_count < 2) {
    scene_count++;
  }
  pending_count = 0;
  if (pass_images) {
    drop_far(images);
    drop_far(dynamic_images);
    pass++;
    pass_images = 0;
  }
  if (!app->pan) {
    // Keep recently drawn packaged pages decoded. Leaving a paged view for
    // another screen puts all of its layers outside the scene at once:
    // eight three-layer pages at a 768-pixel edge need 28 MiB, and decoding
    // them again took more than half the time of a return to that view.
    // Limit cached tiny pages too.
    size_t remaining = 64 * 1024 * 1024;
    int slots = 48;
    Image **cached = &images;
    while (*cached) {
      Image *image = *cached;
      if (image->paged && !scene_has_image(app, image)) {
        size_t bytes = (size_t)image->w * image->h * 4;
        if (!image->displayed || !slots || bytes > remaining) {
          *cached = image->next;
          drop(image);
          continue;
        }
        remaining -= bytes;
        slots--;
      }
      cached = &image->next;
    }
    for (int i = 0; i < app->nimage; i++) {
      AppImage image = on_display(&app->image[i], 1);
      if (!app_page_image(&image)) {
        continue;
      }
      Image *found = images;
      while (found && !matches(found, &image)) {
        found = found->next;
      }
      if (!found) {
        pending[pending_count++] = image;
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
      drop(image);
    }
  }
}

/* Takes RGBA of *W by *H pixels. */
static unsigned char *resized(unsigned char *rgba, int *w, int *h, int width,
                              int height) {
  if (!rgba || (*w == width && *h == height)) {
    return rgba;
  }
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

static unsigned char *decoded(const AppImage *source, int *w, int *h, int *original_w,
                              int *original_h, int *edge) {
  int whole[2] = {0};
  unsigned char *rgba = decode(source, w, h, whole);
  *original_w = whole[0] ? whole[0] : *w;
  *original_h = whole[0] ? whole[1] : *h;
  *edge = 0;
  if (!rgba) {
    return NULL;
  }
  limited(original_w, original_h, source->decode_edge);
  *edge = raster_edge(source, *original_w, *original_h);
  int width = *original_w, height = *original_h;
  limited(&width, &height, *edge);
  return resized(rgba, w, h, width, height);
}

static GpuImage *premultiplied(unsigned char *rgba, int w, int h) {
  size_t length = (size_t)w * h * 4;
  for (size_t i = 0; i < length; i += 4) {
    unsigned char *p = rgba + i;
    unsigned a = p[3];
    p[0] = (unsigned char)((p[0] * a + 127) / 255);
    p[1] = (unsigned char)((p[1] * a + 127) / 255);
    p[2] = (unsigned char)((p[2] * a + 127) / 255);
  }
  GpuPixels pixels = {rgba, w, h, (size_t)w * 4, 0};
  GpuImage *image = gpu_image_create(&pixels);
  free(rgba);
  return image;
}

/* Takes PIXELS, which are NULL for an image that cannot be decoded. */
static Image *insert(const AppImage *source, GpuImage *pixels, int w, int h,
                     int original_w, int original_h, int edge) {
  Image *image = calloc(1, sizeof *image);
  if (!image) {
    gpu_image_release(pixels);
    return NULL;
  }
  gpu_image_renewable(pixels);
  image->original_w = original_w;
  image->original_h = original_h;
  image->edge = edge;
  image->bytes = source->bytes;
  image->resource = source->resource;
  image->paged = source->paged;
  image->w = w;
  image->h = h;
  image->pixels = pixels;
  image->failed = !pixels;
  Image **cache = source->resource < 0 ? &dynamic_images : &images;
  image->next = *cache;
  *cache = image;
  return image;
}

static Image *cached(const AppImage *source) {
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
  return NULL;
}

static int resident(const Image *image) {
  return image->pixels && gpu_image_usable(image->pixels);
}

/* The entry of SOURCE with PIXELS, which it takes. */
static Image *store(const AppImage *source, GpuImage *pixels, int w, int h,
                    int original_w, int original_h, int edge) {
  Image *image = pixels ? cached(source) : NULL;
  if (!image) {
    image = insert(source, pixels, w, h, original_w, original_h, edge);
    if (!image) {
      fail("out of memory");
    }
    return image;
  }
  if (resident(image) && (!image->edge || (edge && edge <= image->edge))) {
    gpu_image_release(pixels);
    return image;
  }
  drop_pixels(image);
  gpu_image_renewable(pixels);
  image->pixels = pixels;
  image->edge = edge;
  image->w = w;
  image->h = h;
  return image;
}

static Image *load_now(const AppImage *source) {
  int w = 0, h = 0, original_w = 0, original_h = 0, edge = 0;
  unsigned char *rgba = decoded(source, &w, &h, &original_w, &original_h, &edge);
  GpuImage *pixels = rgba ? premultiplied(rgba, w, h) : NULL;
  if (!pixels && source->resource >= 0) {
    fail(rgba ? "out of memory" : "cannot decode imported image resource");
  }
  return store(source, pixels, w, h, original_w, original_h, edge);
}

static void decode_job(void *payload) {
  Job *job = payload;
  unsigned char *rgba = decoded(&job->source, &job->w, &job->h, &job->original_w,
                                &job->original_h, &job->edge);
  job->pixels = rgba ? premultiplied(rgba, job->w, job->h) : NULL;
  job->failed = !job->pixels;
}

static void decode_done(void *payload) {
  Job *job = payload;
  pthread_mutex_lock(&decoder.lock);
  job->next = decoder.done;
  decoder.done = job;
  pthread_mutex_unlock(&decoder.lock);
  uint64_t one = 1;
  ssize_t written = write(decoder.wake, &one, sizeof one);
  (void)written;
}

static int decode_start(void) {
  if (decoder.pool) {
    return 1;
  }
  decoder.wake = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
  if (decoder.wake < 0) {
    return 0;
  }
  long cores = sysconf(_SC_NPROCESSORS_ONLN);
  unsigned workers = cores > 8 ? 4 : cores > 2 ? (unsigned)cores / 2 : 1;
  ZxExecutorConfig config = {.workers = workers, .capacity = 64, .name = "zx-decode"};
  decoder.pool = zx_executor_create(&config);
  if (!decoder.pool) {
    close(decoder.wake);
    decoder.wake = -1;
  }
  return decoder.pool != NULL;
}

static int same_job(const AppImage *a, const AppImage *b) {
  return a->resource == b->resource && (a->resource < 0 || a->bytes == b->bytes);
}

static Job *running(const AppImage *source) {
  Job *job = decoder.running;
  while (job && !same_job(&job->source, source)) {
    job = job->next;
  }
  return job;
}

static void job_free(Job *job) {
  free(job->copy);
  free(job);
}

/* AWAITED asks for a new scene when the image is there, which also asks again for a
 * size that a worker was not told of. */
static void decode_later(const AppImage *source, int awaited) {
  Job *tracked = running(source);
  if (tracked) {
    tracked->awaited |= awaited;
    return;
  }
  if (!decode_start()) {
    load_now(source);
    return;
  }
  Job *job = calloc(1, sizeof *job);
  tracked = calloc(1, sizeof *tracked);
  if (!job || !tracked) {
    fail("out of memory");
  }
  job->source = *source;
  snprintf(job->mime, sizeof job->mime, "%s", source->mime ? source->mime : "");
  job->source.mime = job->mime;
  job->source.load = NULL;
  job->source.result = NULL;
  job->source.source = NULL;
  tracked->source = job->source;
  tracked->awaited = awaited;
  if (source->resource < 0) {
    job->copy = malloc(source->length);
    if (!job->copy) {
      fail("out of memory");
    }
    memcpy(job->copy, source->bytes, source->length);
    job->source.bytes = job->copy;
  }
  if (zx_executor_submit(
          decoder.pool,
          (ZxTask){.run = decode_job, .finish = decode_done, .payload = job})) {
    decoder.refused = 1;
    job_free(job);
    free(tracked);
    return;
  }
  tracked->next = decoder.running;
  decoder.running = tracked;
}

/* Whether a scene waits for SOURCE. */
static int forget_running(const AppImage *source) {
  Job **slot = &decoder.running;
  while (*slot && !same_job(&(*slot)->source, source)) {
    slot = &(*slot)->next;
  }
  Job *job = *slot;
  if (!job) {
    return 0;
  }
  int awaited = job->awaited;
  *slot = job->next;
  free(job);
  return awaited;
}

static int collect(void) {
  if (decoder.wake < 0) {
    return 0;
  }
  uint64_t count;
  ssize_t drained = read(decoder.wake, &count, sizeof count);
  (void)drained;
  pthread_mutex_lock(&decoder.lock);
  Job *done = decoder.done;
  decoder.done = NULL;
  pthread_mutex_unlock(&decoder.lock);
  int ready = decoder.refused && done;
  decoder.refused = 0;
  while (done) {
    Job *job = done;
    done = job->next;
    ready |= forget_running(&job->source);
    if (job->failed && job->source.resource >= 0) {
      fail("cannot decode imported image resource");
    }
    store(&job->source, job->pixels, job->w, job->h, job->original_w, job->original_h,
          job->edge);
    job_free(job);
  }
  return ready;
}

static int wake_descriptor(void) {
  return decoder.wake;
}

static int asynchronous(const AppImage *source) {
  return source->resource >= 0 && !source->load && source->bytes;
}

static int shows(const Image *image, const AppImage *source) {
  return resident(image) && (!image->edge || !cropped(source));
}

/* A packaged image in another size than SOURCE needs. */
static Image *other_size(const AppImage *source) {
  Image *image = source->resource < 0 ? NULL : images;
  while (image && !(image->bytes == source->bytes && shows(image, source))) {
    image = image->next;
  }
  return image;
}

/* The image, decoded if a scene can show it where it is, or NULL while a worker is at
 * it. DISTANCE is the way to the visible part. */
static Image *load(const AppImage *source, float distance) {
  Image *image = cached(source);
  if (image && (image->failed || (shows(image, source) && detailed(image, source)))) {
    return image;
  }
  if (distance > AHEAD && (image || !source->result)) {
    return image;
  }
  /* Something to show until the right size is there. */
  Image *meanwhile = image && shows(image, source) ? image : other_size(source);
  /* The first captured scene must already contain its visible artwork, and an image
   * that was there before doesn't go blank. Later scenes decode new packaged images
   * on the worker queue, like everything on its way into sight. */
  if (distance > 0 || meanwhile ||
      (!image && scene_count > 1 && asynchronous(source))) {
    decode_later(source, distance <= 0 || source->result);
    return meanwhile ? meanwhile : image;
  }
  return load_now(source);
}

static int prepare_page(void) {
  while (pending_count) {
    const AppImage *page = &pending[--pending_count];
    if (!cached(page)) {
      decode_later(page, 1);
    }
  }
  return 0;
}

static GpuImage *coverage(Image *image, const AppImage *source) {
  if (image->mask) {
    return image->mask;
  }
  int w = 0, h = 0;
  unsigned char *rgba = decode(source, &w, &h, NULL);
  rgba = resized(rgba, &w, &h, image->w, image->h);
  if (!rgba) {
    return NULL;
  }
  for (size_t i = 0; i < (size_t)w * h; i++) {
    rgba[i] = rgba[i * 4 + 3];
  }
  GpuPixels pixels = {rgba, w, h, (size_t)w, 1};
  image->mask = gpu_image_create(&pixels);
  gpu_image_renewable(image->mask);
  free(rgba);
  return image->mask;
}

int x11_image_capture(GpuBuilder *builder, const AppImage *source) {
  AppImage resolved = *source;
  if (!app_load_image(&resolved)) {
    return 1;
  }
  source = &resolved;
  AppImage shown = on_display(source, gpu_builder_scale(builder));
  float distance =
      gpu_builder_distance(builder, source->x, source->y, source->w, source->h);
  Image *image = load(&shown, distance);
  if (!image) {
    return 1;
  }
  image->distance = image->pass == pass ? fminf(image->distance, distance) : distance;
  image->pass = pass;
  pass_images = 1;
  app_image_result(source, !image->failed);
  if (distance > 0 && !gpu_builder_moving(builder)) {
    return 1;
  }
  // Speculative neighbours and live provider images cannot displace artwork
  // the user actually saw when a carousel unmounts.
  if (app_page_image(source)) {
    image->displayed = 1;
  }
  if (!shows(image, source)) {
    return 1;
  }
  int sw = source->sw ? source->sw : image->w;
  int sh = source->sh ? source->sh : image->h;
  if (source->sx < 0 || source->sy < 0 || sw <= 0 || sh <= 0 ||
      sw > image->w - source->sx || sh > image->h - source->sy) {
    fail("source rectangle exceeds image");
  }
  if (source->w <= 0 || source->h <= 0) {
    return 1;
  }
  double sx = resolved.sx, sy = resolved.sy, width = sw, height = sh;
  if (source->object_fit == OBJECT_COVER) {
    /* The object may land between source pixels. Keep the crop fractional
     * in texture coordinates to avoid a one-pixel jump on resize. */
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
      int fitted = (int)((int64_t)resolved.h * sw / sh);
      resolved.x += (int64_t)(resolved.w - fitted) * x / 100;
      resolved.w = fitted > 0 ? fitted : 1;
    } else {
      int fitted = (int)((int64_t)resolved.w * sh / sw);
      resolved.y += (int64_t)(resolved.h - fitted) * y / 100;
      resolved.h = fitted > 0 ? fitted : 1;
    }
  }
  float x = resolved.x + (resolved.frame_x - roundf(resolved.frame_x));
  float y = resolved.y + (resolved.frame_y - roundf(resolved.frame_y));
  float u0 = (float)(sx / image->w), v0 = (float)(sy / image->h);
  float u1 = (float)((sx + width) / image->w), v1 = (float)((sy + height) / image->h);
  float at[] = {x, y, resolved.w, resolved.h};
  if (x11_gpu_scale() != 1) {
    int across, down;
    gpu_builder_snap(builder, at, &across, &down);
  }
  if (source->tinted) {
    GpuImage *mask = coverage(image, &shown);
    return mask && gpu_builder_image(
                       builder, mask, at[0], at[1], at[2], at[3], source->radius,
                       (uint32_t)(source->tint & 0xffffff) << 8 | 255, u0, v0, u1, v1);
  }
  return gpu_builder_image(builder, image->pixels, at[0], at[1], at[2], at[3],
                           source->radius, 0xffffffff, u0, v0, u1, v1);
}

void x11_images_close(void) {
  if (decoder.pool) {
    zx_executor_destroy(decoder.pool);
    decoder.pool = NULL;
  }
  while (decoder.done) {
    Job *job = decoder.done;
    decoder.done = job->next;
    gpu_image_release(job->pixels);
    job_free(job);
  }
  while (decoder.running) {
    Job *job = decoder.running;
    decoder.running = job->next;
    free(job);
  }
  if (decoder.wake >= 0) {
    close(decoder.wake);
    decoder.wake = -1;
  }
  memset(metadata, 0, sizeof metadata);
  metadata_next = 0;
  pending_count = 0;
  scene_count = 0;
  pass_images = 0;
  while (images) {
    Image *next = images->next;
    drop(images);
    images = next;
  }
  while (dynamic_images) {
    Image *next = dynamic_images->next;
    drop(dynamic_images);
    dynamic_images = next;
  }
}
