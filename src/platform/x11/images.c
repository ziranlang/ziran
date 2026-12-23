#include "images.h"
#include "gpu_view.h"
#include "../gpu/jpeg.h"
#include "../gpu/pictures.h"
#include "../../runtime/threading.h"
#include "../../ui/layout/images.h"
#include "../../zx/picture_file.h"
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <malloc.h>
#include <png.h>
#include <webp/decode.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/stat.h>
#include <unistd.h>

/* Decodes the pictures of an app for the shared cache, on worker threads. */
static struct {
  ZxExecutor *pool;
  int wake; /* readable when a picture is done */
  int closing;
} decoder = {.wake = -1};

enum {
  IDLE_BYTES = 64 << 20,
  FILE_BYTES = 64 << 20,
  KEPT_BYTES = 4 << 20,
  TASKS = 512
};

static _Noreturn void fail(const char *message) {
  fprintf(stderr, "x11 image: %s\n", message);
  x11_gpu_exit();
}

static int dimensions(unsigned w, unsigned h) {
  return w && h && w <= 16384 && h <= 16384 && (uint64_t)w * h <= 16777216;
}

/* What decode found out about a picture for JOB: the size of the encoded one, and how
 * many pixels to take together. */
typedef struct {
  int job, w, h, reduction;
} Whole;

typedef struct {
  const AppImage *source;
  Whole *whole;
  int w, h; /* of the encoded image, or 0 for one that is too large */
} Loading;

/* The rows or columns that are left of LENGTH. */
static int reduced(int length, int reduction) {
  return (length + reduction - 1) / reduction;
}

static void sized(GdkPixbufLoader *loader, int w, int h, void *data) {
  Loading *loading = data;
  Whole *whole = loading->whole;
  /* A JPEG image can be decoded smaller for a fraction of the time and memory. */
  int smaller = whole && !strcmp(loading->source->mime, "image/jpeg");
  int fits = smaller || dimensions((unsigned)w, (unsigned)h);
  if (fits && whole) {
    whole->w = w;
    whole->h = h;
    whole->reduction = gpu_picture_reduce(whole->job, w, h);
    fits = whole->reduction > 0;
    if (smaller && whole->reduction > 1) {
      gdk_pixbuf_loader_set_size(loader, reduced(w, whole->reduction),
                                 reduced(h, whole->reduction));
    }
  }
  if (fits) {
    loading->w = w;
    loading->h = h;
  } else {
    gdk_pixbuf_loader_set_size(loader, 1, 1);
  }
}

/* Gives LOADER the bytes of SOURCE, or of FILE unless it's NULL. A photo then never
 * lies in memory as a whole. */
static int feed(GdkPixbufLoader *loader, const AppImage *source, FILE *file) {
  if (!file) {
    return gdk_pixbuf_loader_write(loader, source->bytes, source->length, NULL);
  }
  unsigned char part[1 << 16];
  size_t length;
  int well = 1;
  while (well && (length = fread(part, 1, sizeof part, file)) > 0) {
    well = gdk_pixbuf_loader_write(loader, part, length, NULL);
  }
  return well && !ferror(file);
}

/* With WHOLE the result may already be as small as the picture is shown. */
static unsigned char *load_gdk(const AppImage *source, FILE *file, int *w, int *h,
                               Whole *whole) {
  GdkPixbufLoader *loader = gdk_pixbuf_loader_new_with_mime_type(source->mime, NULL);
  if (!loader) {
    return NULL;
  }
  Loading loading = {.source = source, .whole = whole};
  g_signal_connect(loader, "size-prepared", G_CALLBACK(sized), &loading);
  int read = feed(loader, source, file);
  int closed = gdk_pixbuf_loader_close(loader, NULL);
  GdkPixbuf *pixels = gdk_pixbuf_loader_get_pixbuf(loader);
  unsigned char *rgba = NULL;
  if (read && closed && loading.w && pixels) {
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

static unsigned char *decode(const AppImage *source, int *w, int *h, Whole *whole);

static unsigned char *decode_file(const ZxPictureFile *place, int resource, int *w,
                                  int *h, Whole *whole) {
  FILE *file = fopen(place->path, "rb");
  if (!file) {
    return NULL;
  }
  AppImage source = {.mime = place->mime, .resource = resource};
  unsigned char *bytes = NULL, *rgba = NULL;
  struct stat now;
  if (!strcmp(place->mime, "image/jpeg")) {
    rgba = load_gdk(&source, file, w, h, whole);
  } else if (!fstat(fileno(file), &now) && now.st_size > 0 &&
             now.st_size <= FILE_BYTES && (bytes = malloc((size_t)now.st_size))) {
    source.bytes = bytes;
    source.length = fread(bytes, 1, (size_t)now.st_size, file);
    rgba = decode(&source, w, h, whole);
  }
  free(bytes);
  fclose(file);
  return rgba;
}

static unsigned char *decode(const AppImage *source, int *w, int *h, Whole *whole) {
  if (!strcmp(source->mime, ZX_PICTURE_FILE)) {
    return decode_file((const ZxPictureFile *)source->bytes, source->resource, w, h,
                       whole);
  }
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
    return load_gdk(source, NULL, w, h, whole);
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
  if (!strcmp(source->mime, ZX_PICTURE_FILE)) {
    const ZxPictureFile *file = (const ZxPictureFile *)source->bytes;
    *w = file->width;
    *h = file->height;
    return 1;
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
    } else if (!strcmp(source->mime, "image/jpeg")) {
      JpegHead head;
      if (jpeg_head(source->bytes, source->length, &head) && jpeg_fits(&head)) {
        entry->w = head.w;
        entry->h = head.h;
      }
    } else if (!strcmp(source->mime, "image/x-ziran-rgba")) {
      rgba_dimensions(source, &entry->w, &entry->h);
    } else {
      GdkPixbufLoader *loader =
          gdk_pixbuf_loader_new_with_mime_type(source->mime, NULL);
      if (loader) {
        g_signal_connect(loader, "size-prepared", G_CALLBACK(metadata_sized), entry);
        /* The size stands near the start. Reading on would decode the whole picture
         * on the program's thread. */
        size_t at = 0;
        int reads = 1;
        while (reads && !entry->w && at < source->length) {
          size_t part = source->length - at < 4096 ? source->length - at : 4096;
          reads = gdk_pixbuf_loader_write(loader, source->bytes + at, part, NULL);
          at += part;
        }
        gdk_pixbuf_loader_close(loader, NULL);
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

static void premultiply(unsigned char *rgba, size_t length) {
  for (size_t i = 0; i < length; i += 4) {
    unsigned char *p = rgba + i;
    unsigned a = p[3];
    p[0] = (unsigned char)((p[0] * a + 127) / 255);
    p[1] = (unsigned char)((p[1] * a + 127) / 255);
    p[2] = (unsigned char)((p[2] * a + 127) / 255);
  }
}

static void decode_picture(int job, const AppImage *source) {
  Whole whole = {.job = job};
  int w = 0, h = 0;
  unsigned char *rgba = decode(source, &w, &h, &whole);
  if (rgba && !whole.w) {
    whole = (Whole){job, w, h, gpu_picture_reduce(job, w, h)};
  }
  if (rgba && whole.reduction > 0) {
    int width = reduced(whole.w, whole.reduction),
        height = reduced(whole.h, whole.reduction);
    rgba = resized(rgba, &w, &h, width, height);
  }
  if (rgba && whole.reduction > 0) {
    premultiply(rgba, (size_t)w * h * 4);
    gpu_picture_take(job, rgba, w, h);
  } else {
    free(rgba);
    gpu_picture_done(job, NULL);
  }
}

static int decode_now(int job, const AppImage *source, int now) {
  (void)now;
  if (!gpu_picture_wanted(job)) {
    return 0;
  }
  decode_picture(job, source);
  return 1;
}

/* Runs on a worker. */
static void decode_next(void *unused) {
  (void)unused;
  unsigned char *bytes;
  size_t length;
  char mime[GPU_PICTURE_MIME];
  int job = __atomic_load_n(&decoder.closing, __ATOMIC_ACQUIRE)
                ? 0
                : gpu_picture_next(&bytes, &length, mime);
  if (job) {
    decode_picture(
        job,
        &(AppImage){.bytes = bytes, .length = length, .mime = mime, .resource = -1});
    gpu_picture_bytes_free(bytes, length);
    uint64_t one = 1;
    ssize_t written = write(decoder.wake, &one, sizeof one);
    (void)written;
  }
}

static int decoder_start(void) {
  if (decoder.pool) {
    return 1;
  }
  decoder.wake = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
  if (decoder.wake < 0) {
    return 0;
  }
  long cores = sysconf(_SC_NPROCESSORS_ONLN);
  unsigned workers = cores > 8 ? 4 : cores > 2 ? (unsigned)cores / 2 : 1;
  ZxExecutorConfig config = {
      .workers = workers, .capacity = TASKS, .name = "zx-decode"};
  decoder.closing = 0;
#ifdef __GLIBC__
  /* Otherwise each worker keeps the largest memory that a photo has taken. */
  mallopt(M_MMAP_THRESHOLD, KEPT_BYTES);
  mallopt(M_TRIM_THRESHOLD, KEPT_BYTES);
#endif
  decoder.pool = zx_executor_create(&config);
  if (!decoder.pool) {
    close(decoder.wake);
    decoder.wake = -1;
  }
  return decoder.pool != NULL;
}

static int wake_decoder(void) {
  return decoder_start() &&
         !zx_executor_submit(decoder.pool, (ZxTask){.run = decode_next});
}

static int wake_descriptor(void) {
  return decoder.wake;
}

static int collect(void) {
  if (decoder.wake < 0) {
    return 0;
  }
  uint64_t count;
  ssize_t drained = read(decoder.wake, &count, sizeof count);
  (void)drained;
  return gpu_pictures_collect();
}

int x11_image_capture(GpuBuilder *builder, const AppImage *source) {
  AppImage loaded = *source;
  if (!(app_load_picture(&loaded) ? gpu_picture_capture(builder, &loaded)
                                  : gpu_picture_missing(builder, source))) {
    const char *error = gpu_pictures_error();
    fail(*error ? error : "out of memory");
  }
  return 1;
}

static void begin(const App *app) {
  gpu_pictures_begin(app, x11_gpu_scale(), 1);
}

void x11_images_close(void) {
  if (decoder.pool) {
    __atomic_store_n(&decoder.closing, 1, __ATOMIC_RELEASE);
    zx_executor_destroy(decoder.pool);
    decoder.pool = NULL;
  }
  if (decoder.wake >= 0) {
    close(decoder.wake);
    decoder.wake = -1;
  }
  gpu_pictures_close();
  memset(metadata, 0, sizeof metadata);
  metadata_next = 0;
}

void x11_images_prepare(void) {
  gpu_pictures_open(&(GpuPictureHost){.decode = decode_now,
                                      .wake = wake_decoder,
                                      .idle = IDLE_BYTES,
                                      .late = 1,
                                      .fades = 1,
                                      .spare = 6});
  layout_image_measure_host(measure);
  x11_image_host(&(X11ImageHost){.capture = x11_image_capture,
                                 .begin = begin,
                                 .end = gpu_pictures_end,
                                 .close = x11_images_close,
                                 .descriptor = wake_descriptor,
                                 .collect = collect});
}
