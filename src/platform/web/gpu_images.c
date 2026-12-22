#include "gpu_capture.h"
#include "../../ui/image_draw.h"
#include "../../ui/layout/images.h"
#include "../../ui/svg.h"
#include <emscripten.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void web_image_decode(unsigned, const unsigned char *, size_t, const char *, int);
int web_svg_draw(const double *, size_t, int, int, double, unsigned char *);

enum { IMAGE_BYTES = 64 << 20, SVG_ENTRIES = 256, SIZES = 256 };

enum { Pending, Ready, Failed };

typedef struct {
  const unsigned char *bytes;
  size_t length;
  int resource, edge, mask, state;
  unsigned token;
  uint64_t used;
  GpuImage *image;
} Bitmap;

typedef struct {
  uint64_t hash, used;
  int width, height;
  float scale;
  GpuImage *image;
} SvgRaster;

static struct {
  Bitmap *entries;
  size_t count, capacity, bytes;
  uint64_t clock;
  unsigned token;
  WebGpuCapture *notify;
} bitmaps;

/* The natural size of a picture outlives its pixels. Zero: it does not open. */
typedef struct {
  const unsigned char *bytes;
  size_t length;
  int resource, width, height;
} ImageSize;

static struct {
  ImageSize entries[SIZES];
  unsigned next;
} sizes;

static struct {
  SvgRaster *entries;
  size_t count, capacity;
  uint64_t clock;
} svgs;

static void evict(size_t bytes) {
  while (bitmaps.bytes + bytes > IMAGE_BYTES) {
    size_t oldest = bitmaps.count;
    for (size_t i = 0; i < bitmaps.count; i++) {
      if (bitmaps.entries[i].state != Pending &&
          (oldest == bitmaps.count ||
           bitmaps.entries[i].used < bitmaps.entries[oldest].used)) {
        oldest = i;
      }
    }
    if (oldest == bitmaps.count) {
      return;
    }
    Bitmap *b = &bitmaps.entries[oldest];
    if (b->image) {
      bitmaps.bytes -=
          (size_t)gpu_image_width(b->image) * gpu_image_height(b->image) * 4;
      gpu_image_release(b->image);
    }
    *b = bitmaps.entries[--bitmaps.count];
  }
}

/* A tinted image paints its colour through the alpha of the picture alone. */
static GpuImage *picture(const unsigned char *rgba, int width, int height, int mask) {
  if (!mask) {
    return gpu_image_create(&(GpuPixels){rgba, width, height, (size_t)width * 4, 0});
  }
  size_t count = (size_t)width * height;
  unsigned char *alpha = malloc(count);
  if (!alpha) {
    return NULL;
  }
  for (size_t i = 0; i < count; i++) {
    alpha[i] = rgba[i * 4 + 3];
  }
  GpuImage *image = gpu_image_create(&(GpuPixels){alpha, width, height, width, 1});
  free(alpha);
  return image;
}

EMSCRIPTEN_KEEPALIVE unsigned char *zx_web_gpu_image_buffer(size_t bytes) {
  return malloc(bytes);
}

static void image_ready(unsigned token, const unsigned char *rgba, int width,
                        int height, int natural_w, int natural_h) {
  for (size_t i = 0; i < bitmaps.count; i++) {
    Bitmap *b = &bitmaps.entries[i];
    if (b->token != token || b->state != Pending) {
      continue;
    }
    sizes.entries[sizes.next++ % SIZES] =
        (ImageSize){b->bytes, b->length, b->resource, natural_w, natural_h};
    GpuImage *image = rgba ? picture(rgba, width, height, b->mask) : NULL;
    if (image) {
      evict((size_t)width * height * 4);
      bitmaps.bytes += (size_t)width * height * 4;
    }
    b = NULL;
    for (size_t j = 0; j < bitmaps.count; j++) {
      if (bitmaps.entries[j].token == token) {
        b = &bitmaps.entries[j];
      }
    }
    if (!b) {
      gpu_image_release(image);
      return;
    }
    b->image = image;
    b->state = image ? Ready : Failed;
    if (bitmaps.notify && bitmaps.notify->changed) {
      bitmaps.notify->changed(bitmaps.notify->user);
    }
    return;
  }
}

EMSCRIPTEN_KEEPALIVE void zx_web_gpu_image_ready(unsigned token, unsigned char *rgba,
                                                 int width, int height, int natural_w,
                                                 int natural_h) {
  image_ready(token, rgba, width, height, natural_w, natural_h);
  free(rgba);
}

static Bitmap *bitmap(const AppImage *loaded, int *created) {
  *created = 0;
  for (size_t i = 0; i < bitmaps.count; i++) {
    Bitmap *b = &bitmaps.entries[i];
    if (b->bytes == loaded->bytes && b->length == loaded->length &&
        b->resource == loaded->resource && b->edge == loaded->decode_edge &&
        b->mask == (loaded->tinted != 0)) {
      b->used = ++bitmaps.clock;
      return b;
    }
  }
  if (bitmaps.count == bitmaps.capacity) {
    size_t capacity = bitmaps.capacity ? bitmaps.capacity * 2 : 32;
    Bitmap *grown = realloc(bitmaps.entries, capacity * sizeof *grown);
    if (!grown) {
      return NULL;
    }
    bitmaps.entries = grown;
    bitmaps.capacity = capacity;
  }
  Bitmap *b = &bitmaps.entries[bitmaps.count++];
  *b = (Bitmap){.bytes = loaded->bytes,
                .length = loaded->length,
                .resource = loaded->resource,
                .edge = loaded->decode_edge,
                .mask = loaded->tinted != 0,
                .state = Pending,
                .token = ++bitmaps.token,
                .used = ++bitmaps.clock};
  *created = 1;
  return b;
}

static GpuImage *raw_rgba(const AppImage *loaded) {
  if (loaded->length < 8) {
    return NULL;
  }
  const unsigned char *p = loaded->bytes;
  unsigned width = p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24;
  unsigned height = p[4] | p[5] << 8 | p[6] << 16 | (unsigned)p[7] << 24;
  if (!width || !height || width > 16384 || height > 16384 ||
      loaded->length - 8 != (size_t)width * height * 4) {
    return NULL;
  }
  unsigned char *rgba = malloc((size_t)width * height * 4);
  if (!rgba) {
    return NULL;
  }
  for (size_t i = 0; i < (size_t)width * height * 4; i += 4) {
    unsigned alpha = p[8 + i + 3];
    rgba[i] = (unsigned char)((p[8 + i] * alpha + 127) / 255);
    rgba[i + 1] = (unsigned char)((p[8 + i + 1] * alpha + 127) / 255);
    rgba[i + 2] = (unsigned char)((p[8 + i + 2] * alpha + 127) / 255);
    rgba[i + 3] = (unsigned char)alpha;
  }
  GpuImage *image = picture(rgba, (int)width, (int)height, loaded->tinted != 0);
  free(rgba);
  return image;
}

static void decode(Bitmap *entry, const AppImage *loaded) {
  web_image_decode(entry->token, loaded->bytes, loaded->length, loaded->mime,
                   loaded->decode_edge);
}

static int measure(const AppImage *image, int *width, int *height) {
  if (!image->bytes || !image->length) {
    return 0;
  }
  if (image->mime && !strcmp(image->mime, "image/x-ziran-rgba")) {
    if (image->length < 8) {
      return 0;
    }
    *width = image->bytes[0] | image->bytes[1] << 8;
    *height = image->bytes[4] | image->bytes[5] << 8;
    return 1;
  }
  for (size_t i = 0; i < SIZES; i++) {
    ImageSize *s = &sizes.entries[i];
    if (s->bytes == image->bytes && s->length == image->length &&
        s->resource == image->resource) {
      *width = s->width;
      *height = s->height;
      return *width > 0 && *height > 0;
    }
  }
  int created;
  Bitmap *entry = bitmap(image, &created);
  if (entry && (created || entry->state != Pending)) {
    if (entry->image) {
      bitmaps.bytes -=
          (size_t)gpu_image_width(entry->image) * gpu_image_height(entry->image) * 4;
      gpu_image_release(entry->image);
      entry->image = NULL;
    }
    entry->state = Pending;
    decode(entry, image);
  }
  return entry ? -1 : 0;
}

void web_gpu_images_open(WebGpuCapture *host) {
  bitmaps.notify = host;
  layout_image_measure_host(measure);
}

static uint64_t hash_doubles(const double *p, size_t n) {
  uint64_t h = 14695981039346656037ull;
  const unsigned char *bytes = (const unsigned char *)p;
  for (size_t i = 0; i < n * sizeof *p; i++) {
    h = (h ^ bytes[i]) * 1099511628211ull;
  }
  return h;
}

static GpuImage *svg_image(const SvgImage *svg, int width, int height, float scale) {
  size_t count = 0;
  for (size_t i = 0; i < svg->count; i++) {
    count += 8 + svg->paths[i].count * 3;
  }
  double *data = malloc((count ? count : 1) * sizeof *data);
  if (!data) {
    return NULL;
  }
  size_t at = 0;
  for (size_t i = 0; i < svg->count; i++) {
    const SvgPath *path = &svg->paths[i];
    double header[8] = {(double)path->count, path->fill,   path->stroke,
                        path->stroke_width,  path->closed, path->ellipse,
                        path->cap,           path->join};
    memcpy(data + at, header, sizeof header);
    at += 8;
    for (size_t j = 0; j < path->count; j++) {
      data[at++] = path->points[j].x;
      data[at++] = path->points[j].y;
      data[at++] = path->points[j].move;
    }
  }
  uint64_t h = hash_doubles(data, count);
  int pw = (int)lroundf(width * scale), ph = (int)lroundf(height * scale);
  for (size_t i = 0; i < svgs.count; i++) {
    SvgRaster *r = &svgs.entries[i];
    if (r->hash == h && r->width == pw && r->height == ph && r->scale == scale) {
      free(data);
      r->used = ++svgs.clock;
      gpu_image_retain(r->image);
      return r->image;
    }
  }
  unsigned char *rgba = pw > 0 && ph > 0 && pw <= 16384 && ph <= 16384
                            ? malloc((size_t)pw * ph * 4)
                            : NULL;
  GpuImage *image = NULL;
  if (rgba && web_svg_draw(data, count, pw, ph, scale, rgba)) {
    image = gpu_image_create(&(GpuPixels){rgba, pw, ph, (size_t)pw * 4, 0});
  }
  free(rgba);
  free(data);
  if (!image) {
    return NULL;
  }
  if (svgs.count == SVG_ENTRIES) {
    size_t oldest = 0;
    for (size_t i = 1; i < svgs.count; i++) {
      if (svgs.entries[i].used < svgs.entries[oldest].used) {
        oldest = i;
      }
    }
    gpu_image_release(svgs.entries[oldest].image);
    svgs.entries[oldest] = svgs.entries[--svgs.count];
  }
  if (svgs.count == svgs.capacity) {
    size_t capacity = svgs.capacity ? svgs.capacity * 2 : 32;
    SvgRaster *grown = realloc(svgs.entries, capacity * sizeof *grown);
    if (!grown) {
      return image;
    }
    svgs.entries = grown;
    svgs.capacity = capacity;
  }
  gpu_image_retain(image);
  svgs.entries[svgs.count++] = (SvgRaster){h, ++svgs.clock, pw, ph, scale, image};
  return image;
}

int web_gpu_capture_image(void *user, GpuBuilder *b, const AppImage *image) {
  WebGpuCapture *host = user;
  if (image->w <= 0 || image->h <= 0) {
    return 1;
  }
  float scale = host->scale > 0 ? host->scale : 1;
  if (image->svg) {
    GpuImage *svg = svg_image(image->svg, image->w, image->h, scale);
    if (!svg) {
      return 0;
    }
    int ok = gpu_builder_image(b, svg, image->x, image->y, image->w, image->h,
                               image->radius, 0xffffffff, 0, 0, 1, 1);
    gpu_image_release(svg);
    return ok;
  }
  AppImage loaded = *image;
  if (!app_load_image(&loaded)) {
    return 1; /* The program released this picture. */
  }
  if (!loaded.bytes) {
    return 0;
  }
  int raw = loaded.mime && !strcmp(loaded.mime, "image/x-ziran-rgba");
  if (raw && loaded.live_frame) {
    GpuImage *frame = raw_rgba(&loaded);
    int ok = frame && image_draw(b, frame, &loaded);
    gpu_image_release(frame);
    app_image_result(&loaded, ok);
    return ok;
  }
  int created;
  Bitmap *entry = bitmap(&loaded, &created);
  if (!entry) {
    return 0;
  }
  if (raw && created) {
    entry->image = raw_rgba(&loaded);
    entry->state = entry->image ? Ready : Failed;
    if (entry->image) {
      bitmaps.bytes +=
          (size_t)gpu_image_width(entry->image) * gpu_image_height(entry->image) * 4;
    }
  }
  if (entry->state == Failed) {
    app_image_result(&loaded, 0);
    return loaded.result != NULL; /* The program learns of its damaged picture. */
  }
  if (entry->state == Pending) {
    if (created) {
      decode(entry, &loaded);
    }
    return 1;
  }
  int ok = image_draw(b, entry->image, &loaded);
  app_image_result(&loaded, ok);
  return ok;
}
