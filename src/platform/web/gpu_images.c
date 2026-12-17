#include "gpu_capture.h"
#include "../../ui/svg.h"
#include <emscripten.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void web_image_decode(unsigned, const unsigned char *, size_t, const char *, int);
int web_svg_draw(const double *, size_t, int, int, double, unsigned char *);

enum { IMAGE_BYTES = 64 << 20, SVG_ENTRIES = 256 };

enum { Pending, Ready, Failed };

typedef struct {
  const unsigned char *bytes;
  size_t length;
  int resource, edge, state;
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

EMSCRIPTEN_KEEPALIVE unsigned char *zx_web_gpu_image_buffer(size_t bytes) {
  return malloc(bytes);
}

static void image_ready(unsigned token, const unsigned char *rgba, int width,
                        int height) {
  for (size_t i = 0; i < bitmaps.count; i++) {
    Bitmap *b = &bitmaps.entries[i];
    if (b->token != token || b->state != Pending) {
      continue;
    }
    GpuImage *image =
        rgba ? gpu_image_create(&(GpuPixels){rgba, width, height, (size_t)width * 4, 0})
             : NULL;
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
                                                 int width, int height) {
  image_ready(token, rgba, width, height);
  free(rgba);
}

static Bitmap *bitmap(const AppImage *loaded, int *created) {
  *created = 0;
  for (size_t i = 0; i < bitmaps.count; i++) {
    Bitmap *b = &bitmaps.entries[i];
    if (b->bytes == loaded->bytes && b->length == loaded->length &&
        b->resource == loaded->resource && b->edge == loaded->decode_edge) {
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
  *b = (Bitmap){loaded->bytes, loaded->length,  loaded->resource, loaded->decode_edge,
                Pending,       ++bitmaps.token, ++bitmaps.clock,  NULL};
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
  GpuImage *image = gpu_image_create(
      &(GpuPixels){rgba, (int)width, (int)height, (size_t)width * 4, 0});
  free(rgba);
  return image;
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

static int draw(GpuBuilder *b, GpuImage *image, const AppImage *im, float u0, float v0,
                float u1, float v1) {
  uint32_t tint = im->tinted ? (uint32_t)(im->tint << 8) | 255 : 0xffffffff;
  return gpu_builder_image(b, image, im->x + im->frame_x, im->y + im->frame_y, im->w,
                           im->h, im->radius, tint, u0, v0, u1, v1);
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
  if (!app_load_image(&loaded) || !loaded.bytes) {
    return 0;
  }
  int raw = loaded.mime && !strcmp(loaded.mime, "image/x-ziran-rgba");
  if (raw && loaded.live_frame) {
    GpuImage *frame = raw_rgba(&loaded);
    int ok = frame && draw(b, frame, &loaded, 0, 0, 1, 1);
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
    return 0;
  }
  if (entry->state == Pending) {
    if (created) {
      bitmaps.notify = host;
      web_image_decode(entry->token, loaded.bytes, loaded.length, loaded.mime,
                       loaded.decode_edge);
    }
    return 1;
  }
  GpuImage *ready = entry->image;
  float natural_w = loaded.natural_w > 0 ? loaded.natural_w : gpu_image_width(ready);
  float natural_h = loaded.natural_h > 0 ? loaded.natural_h : gpu_image_height(ready);
  float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
  if (loaded.sw > 0 && loaded.sh > 0) {
    u0 = loaded.sx / natural_w;
    v0 = loaded.sy / natural_h;
    u1 = (loaded.sx + loaded.sw) / natural_w;
    v1 = (loaded.sy + loaded.sh) / natural_h;
  }
  int ok = draw(b, ready, &loaded, u0, v0, u1, v1);
  app_image_result(&loaded, ok);
  return ok;
}
