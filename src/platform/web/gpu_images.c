#include "gpu_capture.h"
#include "../gpu/pictures.h"
#include "../../ui/layout/images.h"
#include "../../ui/svg.h"
#include <emscripten.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void web_image_decode(int job, const unsigned char *, size_t, const char *);
void web_image_measure(const unsigned char *, size_t, int resource, const char *);
int web_svg_draw(const double *, size_t, int, int, double, double, unsigned char *);

enum { IDLE_BYTES = 32 << 20, SVG_ENTRIES = 256, SIZE_SETS = 256, SIZE_WAYS = 16 };

typedef struct {
  uint64_t hash, used;
  int width, height;
  int logical_width, logical_height;
  GpuImage *image;
} SvgRaster;

static struct {
  SvgRaster *entries;
  size_t count, capacity;
  uint64_t clock;
} svgs;

/* The natural size of a picture outlives its pixels. Zero: it does not open. Below
 * zero: the browser is still looking. */
typedef struct {
  const unsigned char *bytes;
  size_t length;
  int resource, width, height;
} ImageSize;

static struct {
  ImageSize ways[SIZE_WAYS];
  unsigned next;
} sizes[SIZE_SETS];

static WebGpuCapture *notify;

static void changed(int measured) {
  if (notify && notify->changed) {
    notify->changed(notify->user, measured);
  }
}

EMSCRIPTEN_KEEPALIVE unsigned char *zx_web_gpu_image_buffer(size_t bytes) {
  return malloc(bytes);
}

EMSCRIPTEN_KEEPALIVE int zx_web_gpu_image_wanted(int job) {
  return gpu_picture_wanted(job);
}

EMSCRIPTEN_KEEPALIVE int zx_web_gpu_image_reduce(int job, int width, int height) {
  return gpu_picture_reduce(job, width, height);
}

EMSCRIPTEN_KEEPALIVE void zx_web_gpu_image_ready(int job, unsigned char *rgba,
                                                 int width, int height) {
  gpu_picture_take(job, rgba, width, height);
  if (gpu_pictures_collect()) {
    changed(0);
  }
}

static int decode(int job, const AppImage *source, int now) {
  (void)now;
  web_image_decode(job, source->bytes, source->length, source->mime);
  return 1;
}

static ImageSize *size_of(const unsigned char *bytes, size_t length, int resource) {
  ImageSize *ways = sizes[(unsigned)resource % SIZE_SETS].ways;
  for (int i = 0; i < SIZE_WAYS; i++) {
    if (ways[i].bytes == bytes && ways[i].length == length &&
        ways[i].resource == resource) {
      return &ways[i];
    }
  }
  return NULL;
}

EMSCRIPTEN_KEEPALIVE void zx_web_gpu_image_size(const unsigned char *bytes,
                                                size_t length, int resource, int width,
                                                int height) {
  ImageSize *size = size_of(bytes, length, resource);
  if (size) {
    size->width = width;
    size->height = height;
    changed(1);
  }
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
  ImageSize *size = size_of(image->bytes, image->length, image->resource);
  if (!size) {
    unsigned set = (unsigned)image->resource % SIZE_SETS;
    sizes[set].ways[sizes[set].next++ % SIZE_WAYS] =
        (ImageSize){image->bytes, image->length, image->resource, -1, -1};
    web_image_measure(image->bytes, image->length, image->resource, image->mime);
    return -1;
  }
  if (size->width < 0) {
    return -1;
  }
  *width = size->width;
  *height = size->height;
  return *width > 0 && *height > 0;
}

void web_gpu_images_open(WebGpuCapture *host) {
  notify = host;
  gpu_pictures_open(
      &(GpuPictureHost){.decode = decode, .idle = IDLE_BYTES, .waits = 1});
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

static GpuImage *svg_image(const SvgImage *svg, int width, int height, int pw, int ph) {
  size_t count = 0;
  for (size_t i = 0; i < svg->count; i++) {
    const SvgPath *p = &svg->paths[i];
    count += 10 + p->count * 3;
    if (p->fill_gradient) {
      count += 4 + 2 * p->fill_gradient->count;
    }
    if (p->stroke_gradient) {
      count += 4 + 2 * p->stroke_gradient->count;
    }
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
    const SvgGradient *gradients[] = {path->fill_gradient, path->stroke_gradient};
    for (int j = 0; j < 2; j++) {
      const SvgGradient *g = gradients[j];
      data[at++] = g ? g->count : 0;
      if (g) {
        data[at++] = g->x1;
        data[at++] = g->y1;
        data[at++] = g->x2;
        data[at++] = g->y2;
        for (size_t k = 0; k < g->count; k++) {
          data[at++] = g->stops[k].offset;
          data[at++] = g->stops[k].color;
        }
      }
    }
    for (size_t j = 0; j < path->count; j++) {
      data[at++] = path->points[j].x;
      data[at++] = path->points[j].y;
      data[at++] = path->points[j].move;
    }
  }
  uint64_t h = hash_doubles(data, count);
  SvgRaster *known = NULL;
  for (size_t i = 0; i < svgs.count && !known; i++) {
    SvgRaster *r = &svgs.entries[i];
    if (r->hash == h && r->width == pw && r->height == ph &&
        r->logical_width == width && r->logical_height == height) {
      known = r;
    }
  }
  if (known && gpu_image_usable(known->image)) {
    free(data);
    known->used = ++svgs.clock;
    gpu_image_retain(known->image);
    return known->image;
  }
  unsigned char *rgba = pw > 0 && ph > 0 && pw <= 16384 && ph <= 16384
                            ? malloc((size_t)pw * ph * 4)
                            : NULL;
  GpuImage *image = NULL;
  if (rgba && web_svg_draw(data, count, pw, ph, (double)pw / width, (double)ph / height,
                           rgba)) {
    image = gpu_image_take(rgba, pw, ph, 0);
  } else {
    free(rgba);
  }
  free(data);
  if (!image) {
    return NULL;
  }
  gpu_image_renewable(image);
  if (known) { /* its texture went with the context */
    gpu_image_release(known->image);
    gpu_image_retain(image);
    known->image = image;
    known->used = ++svgs.clock;
    return image;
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
  svgs.entries[svgs.count++] =
      (SvgRaster){h, ++svgs.clock, pw, ph, width, height, image};
  return image;
}

int web_gpu_capture_image(void *user, GpuBuilder *b, const AppImage *image) {
  (void)user;
  if (image->w <= 0 || image->h <= 0) {
    return 1;
  }
  if (image->svg) {
    float box[] = {image->x, image->y, image->w, image->h};
    int width, height;
    gpu_builder_snap(b, box, &width, &height);
    GpuImage *svg = svg_image(image->svg, image->w, image->h, width, height);
    if (!svg) {
      return 0;
    }
    int ok = gpu_builder_image(b, svg, box[0], box[1], box[2], box[3], image->radius,
                               0xffffffff, 0, 0, 1, 1);
    gpu_image_release(svg);
    return ok;
  }
  AppImage loaded = *image;
  if (!app_load_image(&loaded)) {
    return gpu_picture_missing(b, image);
  }
  return gpu_picture_capture(b, &loaded);
}
