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
 * regardless of its crops. */
typedef struct Image {
  const unsigned char *bytes;
  GpuImage *pixels, *mask;
  int w, h, resource, paged, displayed;
  int original_w, original_h, edge;
  struct Image *next;
} Image;

static Image *images;
static Image *dynamic_images;
static void prune(const App *);
static int prepare_page(void);
static AppImage pending[MAX_IMAGE];
static int pending_count;
static unsigned scene_count;

static int measure(const AppImage *, int *, int *);

typedef struct Job {
  AppImage source;
  char mime[64];
  GpuImage *pixels;
  int w, h, original_w, original_h, edge, failed;
  struct Job *next;
} Job;

static struct {
  ZxExecutor *pool;
  int wake;
  pthread_mutex_t lock;
  Job *done;
  Job *running;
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

/* The picture with the pixels it covers, for whoever chooses how large to decode it.
 * Only the UI thread knows the display's scale. */
static AppImage on_display(const AppImage *source) {
  AppImage image = *source;
  image.w = (int)ceilf(image.w * x11_gpu_scale());
  image.h = (int)ceilf(image.h * x11_gpu_scale());
  return image;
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
    AppImage source = on_display(&app->image[i]);
    if (source.resource == image->resource && app_load_image(&source) &&
        (image->resource < 0 || matches(image, &source))) {
      return 1;
    }
  }
  return 0;
}

static void drop(Image *image) {
  gpu_image_release(image->pixels);
  gpu_image_release(image->mask);
  free(image);
}

static void prune(const App *app) {
  /* platform_redraw starts each scene here, before capturing visible images. */
  if (scene_count < 2) {
    scene_count++;
  }
  pending_count = 0;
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
      AppImage image = on_display(&app->image[i]);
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

static unsigned char *decoded(const AppImage *source, int *w, int *h, int *original_w,
                              int *original_h, int *edge) {
  unsigned char *rgba = decode(source, w, h);
  *original_w = *w;
  *original_h = *h;
  *edge = rgba ? raster_edge(source, *w, *h) : 0;
  if (*edge) {
    rgba = thumbnail(rgba, w, h, *edge);
  }
  if (rgba && source->decode_edge > 0) {
    rgba = thumbnail(rgba, w, h, source->decode_edge);
  }
  return rgba;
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

static Image *insert(const AppImage *source, GpuImage *pixels, int w, int h,
                     int original_w, int original_h, int edge) {
  Image *image = calloc(1, sizeof *image);
  if (!image) {
    gpu_image_release(pixels);
    return NULL;
  }
  image->original_w = original_w;
  image->original_h = original_h;
  image->edge = edge;
  image->bytes = source->bytes;
  image->resource = source->resource;
  image->paged = source->paged;
  image->w = w;
  image->h = h;
  image->pixels = pixels;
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

static Image *load_now(const AppImage *source) {
  int w = 0, h = 0, original_w = 0, original_h = 0, edge = 0;
  unsigned char *rgba = decoded(source, &w, &h, &original_w, &original_h, &edge);
  GpuImage *pixels = rgba ? premultiplied(rgba, w, h) : NULL;
  Image *image =
      pixels ? insert(source, pixels, w, h, original_w, original_h, edge) : NULL;
  if (!image && source->resource >= 0) {
    fail(rgba ? "out of memory" : "cannot decode imported image resource");
  }
  return image;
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

static int running(const AppImage *source) {
  for (Job *job = decoder.running; job; job = job->next) {
    const AppImage *other = &job->source;
    if (other->bytes == source->bytes && other->w == source->w &&
        other->h == source->h && other->decode_edge == source->decode_edge &&
        other->sx == source->sx && other->sy == source->sy && other->sw == source->sw &&
        other->sh == source->sh && other->html == source->html &&
        other->paged == source->paged) {
      return 1;
    }
  }
  return 0;
}

static void decode_later(const AppImage *source) {
  if (running(source)) {
    return;
  }
  if (!decode_start()) {
    load_now(source);
    return;
  }
  Job *job = calloc(1, sizeof *job);
  if (!job) {
    fail("out of memory");
  }
  job->source = *source;
  snprintf(job->mime, sizeof job->mime, "%s", source->mime ? source->mime : "");
  job->source.mime = job->mime;
  job->source.load = NULL;
  job->source.result = NULL;
  job->source.source = NULL;
  if (zx_executor_submit(
          decoder.pool,
          (ZxTask){.run = decode_job, .finish = decode_done, .payload = job})) {
    free(job);
    return;
  }
  Job *tracked = calloc(1, sizeof *tracked);
  if (!tracked) {
    fail("out of memory");
  }
  tracked->source = job->source;
  tracked->next = decoder.running;
  decoder.running = tracked;
}

static void forget_running(const AppImage *source) {
  for (Job **slot = &decoder.running; *slot; slot = &(*slot)->next) {
    const AppImage *other = &(*slot)->source;
    if (other->bytes == source->bytes && other->w == source->w &&
        other->h == source->h && other->decode_edge == source->decode_edge &&
        other->sx == source->sx && other->sy == source->sy && other->sw == source->sw &&
        other->sh == source->sh && other->html == source->html &&
        other->paged == source->paged) {
      Job *job = *slot;
      *slot = job->next;
      free(job);
      return;
    }
  }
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
  int ready = 0;
  while (done) {
    Job *job = done;
    done = job->next;
    forget_running(&job->source);
    if (job->failed) {
      fail("cannot decode imported image resource");
    }
    if (!cached(&job->source)) {
      if (!insert(&job->source, job->pixels, job->w, job->h, job->original_w,
                  job->original_h, job->edge)) {
        fail("out of memory");
      }
      ready++;
    } else {
      gpu_image_release(job->pixels);
    }
    free(job);
  }
  return ready;
}

static int wake_descriptor(void) {
  return decoder.wake;
}

static int asynchronous(const AppImage *source) {
  return source->resource >= 0 && !source->load && source->bytes;
}

static Image *load(const AppImage *source) {
  Image *image = cached(source);
  if (image) {
    return image;
  }
  /* The first captured scene must already contain its visible artwork.
   * Later scenes keep decoding new packaged images on the worker queue. */
  if (scene_count > 1 && asynchronous(source)) {
    decode_later(source);
    return NULL;
  }
  return load_now(source);
}

static int prepare_page(void) {
  while (pending_count) {
    const AppImage *page = &pending[--pending_count];
    if (!cached(page)) {
      decode_later(page);
    }
  }
  return 0;
}

static GpuImage *coverage(Image *image, const AppImage *source) {
  if (image->mask) {
    return image->mask;
  }
  int w = 0, h = 0, original_w, original_h, edge;
  unsigned char *rgba = decoded(source, &w, &h, &original_w, &original_h, &edge);
  if (!rgba || w != image->w || h != image->h) {
    free(rgba);
    return NULL;
  }
  for (size_t i = 0; i < (size_t)w * h; i++) {
    rgba[i] = rgba[i * 4 + 3];
  }
  GpuPixels pixels = {rgba, w, h, (size_t)w, 1};
  image->mask = gpu_image_create(&pixels);
  free(rgba);
  return image->mask;
}

int x11_image_capture(GpuBuilder *builder, const AppImage *source) {
  AppImage resolved = *source;
  if (!app_load_image(&resolved)) {
    return 1;
  }
  source = &resolved;
  AppImage shown = on_display(source);
  Image *image = load(&shown);
  if (!image && asynchronous(source)) {
    return 1;
  }
  app_image_result(source, image != NULL);
  if (!image) {
    return 1;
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
    free(job);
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
