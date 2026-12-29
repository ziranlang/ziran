#include "three_snapshot.h"
#include "rgba.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define CACHE_AGE 16
/* Decoding and uploading a figure's pictures again takes several frames. Those
 * out of view stay up to this size, enough for two dressed figures. */
#define IDLE_PICTURES ((size_t)48 << 20)
#define RECENT_FRAMES 4

static const char raw_mime[] = "application/x-ziran-owned-rgba";
static const char skin_mime[] = "application/x-ziran-skin-";

enum { SharedGeometry, SharedPixels };

typedef struct {
  int references, kind, resource, edge, width, height, id, lost, encoded;
  uint64_t key;
  const void *source;
  size_t length;
  unsigned age;
  Scene3dGeometry *geometry;
  unsigned char *pixels;
} Shared;

typedef struct Block {
  void *data;
  struct Block *next;
} Block;

struct GpuThreeFrame {
  int references, width, height;
  uint64_t hash, serial;
  Scene3d *scene;
};

struct GpuThreeCache {
  GpuThreeDecoder decode;
  Shared **entries;
  size_t count, capacity;
  unsigned serial;
  GpuThreeFrame *recent[RECENT_FRAMES];
  int recent_count;
};

typedef struct {
  Scene3d scene;
  Block *blocks;
  Shared **shared;
  size_t shared_count, shared_capacity;
  GpuThreeCache *cache;
  int failed, pending;
} Snapshot;

static int grow(void **p, size_t *cap, size_t n, size_t size) {
  if (n <= *cap) {
    return 1;
  }
  size_t c = *cap ? *cap * 2 : 16;
  if (c < n) {
    c = n;
  }
  if (c > SIZE_MAX / size) {
    return 0;
  }
  void *q = realloc(*p, c * size);
  if (!q) {
    return 0;
  }
  *p = q;
  *cap = c;
  return 1;
}

static void shared_release(Shared *e) {
  if (!e || __atomic_sub_fetch(&e->references, 1, __ATOMIC_ACQ_REL)) {
    return;
  }
  if (e->geometry) {
    free(e->geometry->positions);
    free(e->geometry->normals);
    free(e->geometry->uvs);
    free(e->geometry->colors);
    free(e->geometry->line_distances);
    free(e->geometry->indices);
    free(e->geometry);
  }
  free(e->pixels);
  free(e);
}

static Shared *hold(Snapshot *s, Shared *e) {
  if (!grow((void **)&s->shared, &s->shared_capacity, s->shared_count + 1,
            sizeof *s->shared)) {
    shared_release(e);
    s->failed = 1;
    return NULL;
  }
  s->shared[s->shared_count++] = e;
  return e;
}

static int is_lost(const Shared *e) {
  return __atomic_load_n(&e->lost, __ATOMIC_ACQUIRE);
}

static Shared *cached(Snapshot *s, int kind, uint64_t key, const void *source,
                      size_t length, int resource, int edge) {
  GpuThreeCache *c = s->cache;
  for (size_t i = 0; i < c->count; i++) {
    Shared *e = c->entries[i];
    if (!is_lost(e) && e->kind == kind && e->key == key && e->source == source &&
        e->length == length && e->resource == resource && e->edge == edge) {
      e->age = c->serial;
      __atomic_add_fetch(&e->references, 1, __ATOMIC_RELAXED);
      return hold(s, e);
    }
  }
  return NULL;
}

static Shared *publish(Snapshot *s, Shared *e) {
  GpuThreeCache *c = s->cache;
  e->age = c->serial;
  if (grow((void **)&c->entries, &c->capacity, c->count + 1, sizeof *c->entries)) {
    __atomic_add_fetch(&e->references, 1, __ATOMIC_RELAXED);
    c->entries[c->count++] = e;
  }
  return hold(s, e);
}

static void *dup(Snapshot *s, const void *p, size_t count, size_t size) {
  if (!count || !p) {
    return NULL;
  }
  void *q = count <= SIZE_MAX / size ? malloc(count * size) : NULL;
  if (!q) {
    s->failed = 1;
    return NULL;
  }
  return memcpy(q, p, count * size);
}

static void *own(Snapshot *s, void *p) {
  if (!p) {
    return NULL;
  }
  Block *b = malloc(sizeof *b);
  if (!b) {
    free(p);
    s->failed = 1;
    return NULL;
  }
  *b = (Block){p, s->blocks};
  s->blocks = b;
  return p;
}

static void *copy(Snapshot *s, const void *p, size_t count, size_t size) {
  return own(s, dup(s, p, count, size));
}

static const char *text(Snapshot *s, const char *p) {
  return p ? copy(s, p, strlen(p) + 1, 1) : NULL;
}

static const Scene3dGeometry *geometry(Snapshot *s, const Scene3dGeometry *from) {
  size_t n = from->vertex_count;
  Shared *e = from->key ? cached(s, SharedGeometry, from->key, NULL, n, 0, 0) : NULL;
  if (e || s->failed) {
    return e ? e->geometry : NULL;
  }
  e = calloc(1, sizeof *e);
  Scene3dGeometry *g = e ? malloc(sizeof *g) : NULL;
  if (!g || n > SIZE_MAX / 3) {
    free(e);
    free(g);
    s->failed = 1;
    return NULL;
  }
  *e = (Shared){.references = 1, .kind = SharedGeometry, .key = from->key, .length = n};
  *g = *from;
  g->references = NULL;
  g->positions = dup(s, from->positions, n * 3, sizeof(float));
  g->normals = dup(s, from->normals, n * 3, sizeof(float));
  g->uvs = dup(s, from->uvs, n * 2, sizeof(float));
  g->colors = dup(s, from->colors, n * 3, sizeof(float));
  g->line_distances = dup(s, from->line_distances, n, sizeof(float));
  g->indices = dup(s, from->indices, from->index_count, sizeof(uint32_t));
  e->geometry = g;
  if (s->failed) {
    shared_release(e);
    return NULL;
  }
  e = from->key ? publish(s, e) : hold(s, e);
  return e ? e->geometry : NULL;
}

/* A model that closes leaves its handles and memory to the next one. The ends of
 * an encoded file, with its size and checksum, tell their pictures apart. */
static uint64_t fingerprint(const AppImage *image) {
  uint64_t hash = UINT64_C(14695981039346656037);
  size_t edge = image->length < 64 ? image->length : 64;
  for (size_t i = 0; i < edge; i++) {
    hash = (hash ^ image->bytes[i]) * UINT64_C(1099511628211);
    hash = (hash ^ image->bytes[image->length - 1 - i]) * UINT64_C(1099511628211);
  }
  return hash;
}

/* Pictures in sRGB and in linear colors become textures of their own. */
static AppImage image(Snapshot *s, const AppImage *src, int srgb) {
  static int next_id;
  AppImage dst = *src, loaded = *src;
  dst.svg = NULL;
  dst.scene3d = NULL;
  dst.bytes = NULL;
  dst.length = 0;
  dst.mime = NULL;
  dst.load = NULL;
  dst.result = NULL;
  dst.source = NULL;
  dst.paged = 0;
  if (!app_load_image(&loaded) || !loaded.bytes) {
    return dst;
  }
  if (loaded.mime && !strncmp(loaded.mime, skin_mime, sizeof skin_mime - 1)) {
    dst.bytes = copy(s, loaded.bytes, loaded.length, 1);
    dst.length = loaded.length;
    dst.mime = text(s, loaded.mime);
    return dst;
  }
  int raw = loaded.mime && !strcmp(loaded.mime, "image/x-ziran-rgba");
  uint64_t key = (raw ? 0 : fingerprint(&loaded) << 1) | (srgb != 0);
  Shared *e = cached(s, SharedPixels, key, loaded.bytes, loaded.length, src->resource,
                     loaded.decode_edge);
  if (!e && !s->failed) {
    int w = 0, h = 0;
    /* Raster canvas handles already contain straight pixels. Platform image
     * codecs only accept encoded files. */
    unsigned char *rgba =
        raw ? gpu_decode_rgba(&loaded, &w, &h) : s->cache->decode(&loaded, &w, &h);
    if (!rgba && w < 0) {
      s->pending = 1;
      return dst;
    }
    app_image_result(&loaded, rgba != NULL);
    if (!rgba || w <= 0 || h <= 0 || (size_t)w > SIZE_MAX / 4 / (size_t)h) {
      free(rgba);
      s->failed |= src->resource >= 0;
      return dst;
    }
    e = calloc(1, sizeof *e);
    if (!e) {
      free(rgba);
      s->failed = 1;
      return dst;
    }
    *e = (Shared){.references = 1,
                  .kind = SharedPixels,
                  .key = key,
                  .encoded = !raw,
                  .resource = src->resource,
                  .edge = loaded.decode_edge,
                  .width = w,
                  .height = h,
                  .id = __atomic_add_fetch(&next_id, 1, __ATOMIC_RELAXED),
                  .source = loaded.bytes,
                  .length = loaded.length,
                  .pixels = rgba};
    e = publish(s, e);
  }
  if (!e) {
    return dst;
  }
  dst.bytes = (const unsigned char *)e;
  dst.length = (size_t)e->width * e->height * 4;
  dst.mime = raw_mime;
  dst.resource = -e->id;
  dst.natural_w = e->width;
  dst.natural_h = e->height;
  dst.natural_checked = 1;
  return dst;
}

static Shared *picture(const AppImage *im) {
  return im && im->mime && !strcmp(im->mime, raw_mime) ? (Shared *)im->bytes : NULL;
}

unsigned char *gpu_three_picture_take(const AppImage *im, int *w, int *h) {
  Shared *e = picture(im);
  unsigned char *p = e ? __atomic_exchange_n(&e->pixels, NULL, __ATOMIC_ACQ_REL) : NULL;
  if (p) {
    __atomic_add_fetch(&e->references, 1, __ATOMIC_RELAXED);
    *w = e->width;
    *h = e->height;
  }
  return p;
}

int gpu_three_picture_wanted(const void *picture) {
  const Shared *e = picture;
  return __atomic_load_n(&e->references, __ATOMIC_ACQUIRE) > 1;
}

void gpu_three_picture_gone(const void *picture) {
  Shared *e = (Shared *)picture;
  __atomic_store_n(&e->lost, 1, __ATOMIC_RELEASE);
  shared_release(e);
}

unsigned char *gpu_three_snapshot_decode(const AppImage *im, int *w, int *h) {
  const Shared *e = picture(im);
  const unsigned char *pixels =
      e ? __atomic_load_n(&e->pixels, __ATOMIC_ACQUIRE) : NULL;
  unsigned char *p = pixels ? malloc(im->length) : NULL;
  if (!p) {
    return NULL;
  }
  memcpy(p, pixels, im->length);
  *w = im->natural_w;
  *h = im->natural_h;
  return p;
}

GpuThreeCache *gpu_three_cache_create(GpuThreeDecoder decode) {
  GpuThreeCache *c = decode ? calloc(1, sizeof *c) : NULL;
  if (c) {
    c->decode = decode;
  }
  return c;
}

GpuThreeFrame *gpu_three_frame_retain(GpuThreeFrame *frame) {
  __atomic_add_fetch(&frame->references, 1, __ATOMIC_RELAXED);
  return frame;
}

void gpu_three_frame_release(GpuThreeFrame *frame) {
  if (frame && !__atomic_sub_fetch(&frame->references, 1, __ATOMIC_ACQ_REL)) {
    gpu_three_snapshot_destroy(frame->scene);
    free(frame);
  }
}

const Scene3d *gpu_three_frame_scene(const GpuThreeFrame *frame) {
  return frame ? frame->scene : NULL;
}

void gpu_three_cache_destroy(GpuThreeCache *c) {
  if (!c) {
    return;
  }
  for (int i = 0; i < c->recent_count; i++) {
    gpu_three_frame_release(c->recent[i]);
  }
  for (size_t i = 0; i < c->count; i++) {
    shared_release(c->entries[i]);
  }
  free(c->entries);
  free(c);
}

void gpu_three_snapshot_destroy(Scene3d *scene) {
  if (!scene) {
    return;
  }
  Snapshot *s = (Snapshot *)scene;
  Block *b = s->blocks;
  while (b) {
    Block *next = b->next;
    free(b->data);
    free(b);
    b = next;
  }
  for (size_t i = 0; i < s->shared_count; i++) {
    shared_release(s->shared[i]);
  }
  free(s->shared);
  free(s);
}

static const Scene3dMaterial *material(Snapshot *s, const Scene3dMaterial *from) {
  Scene3dMaterial *m = copy(s, from, 1, sizeof *m);
  if (!m) {
    return NULL;
  }
  m->vertex_shader = text(s, from->vertex_shader);
  m->fragment_shader = text(s, from->fragment_shader);
  if (m->has_map) {
    m->map = image(s, &from->map, s->scene.output_srgb != 0);
  } else {
    memset(&m->map, 0, sizeof m->map);
  }
  if (from->uniform_count && !from->uniforms) {
    s->failed = 1;
    return NULL;
  }
  m->uniforms = copy(s, from->uniforms, from->uniform_count, sizeof(Scene3dUniform));
  for (size_t j = 0; j < m->uniform_count && !s->failed; j++) {
    Scene3dUniform *u = &m->uniforms[j];
    u->name = (char *)text(s, from->uniforms[j].name);
    if (u->type == Scene3dUniformTexture) {
      u->image = image(s, &from->uniforms[j].image, 0);
    } else {
      memset(&u->image, 0, sizeof u->image);
    }
  }
  return m;
}

static size_t texture_bytes(const Shared *e) {
  /* Its smaller copies take another third. */
  return (size_t)e->width * e->height * 4 / 3 * 4;
}

static int is_idle(const GpuThreeCache *c, const Shared *e) {
  return c->serial - e->age > CACHE_AGE;
}

static void evict(GpuThreeCache *c) {
  size_t kept = 0, idle = 0;
  for (size_t i = 0; i < c->count; i++) {
    Shared *e = c->entries[i];
    if (is_lost(e) || (is_idle(c, e) && !e->encoded)) {
      shared_release(e);
      continue;
    }
    idle += is_idle(c, e) ? texture_bytes(e) : 0;
    c->entries[kept++] = e;
  }
  c->count = kept;
  while (idle > IDLE_PICTURES) {
    size_t oldest = 0;
    for (size_t i = 1; i < c->count; i++) {
      if (c->serial - c->entries[i]->age > c->serial - c->entries[oldest]->age) {
        oldest = i;
      }
    }
    idle -= texture_bytes(c->entries[oldest]);
    shared_release(c->entries[oldest]);
    c->entries[oldest] = c->entries[--c->count];
  }
}

Scene3d *gpu_three_snapshot(GpuThreeCache *cache, const Scene3d *src) {
  if (!cache || !src || (src->draw_count && !src->draws) ||
      (src->light_count && !src->lights)) {
    return NULL;
  }
  Snapshot *s = calloc(1, sizeof *s);
  if (!s) {
    return NULL;
  }
  cache->serial++;
  s->cache = cache;
  s->scene = *src;
  s->scene.draws = copy(s, src->draws, src->draw_count, sizeof(Scene3dDraw));
  s->scene.lights = copy(s, src->lights, src->light_count, sizeof(Scene3dLight));
  for (size_t i = 0; i < src->draw_count && !s->failed; i++) {
    Scene3dDraw *d = &s->scene.draws[i];
    const Scene3dDraw *from = &src->draws[i];
    if (!from->geometry || !from->material) {
      s->failed = 1;
      break;
    }
    d->geometry = geometry(s, from->geometry);
    size_t previous = 0;
    while (previous < i && src->draws[previous].material != from->material) {
      previous++;
    }
    d->material =
        previous < i ? s->scene.draws[previous].material : material(s, from->material);
  }
  evict(cache);
  if (s->failed || s->pending) {
    gpu_three_snapshot_destroy(&s->scene);
    return NULL;
  }
  s->cache = NULL;
  return &s->scene;
}

static int frame_shows(const GpuThreeFrame *frame, const Shared *e) {
  const Snapshot *s = (const Snapshot *)frame->scene;
  for (size_t i = 0; i < s->shared_count; i++) {
    if (s->shared[i] == e) {
      return 1;
    }
  }
  return 0;
}

int gpu_three_frame_usable(const GpuThreeFrame *frame) {
  const Snapshot *s = (const Snapshot *)frame->scene;
  for (size_t i = 0; i < s->shared_count; i++) {
    if (is_lost(s->shared[i])) {
      return 0;
    }
  }
  return 1;
}

void gpu_three_cache_trim(GpuThreeCache *c, size_t budget, GpuThreeFrame *const *kept,
                          size_t count) {
  if (!c) {
    return;
  }
  while (c->recent_count) {
    gpu_three_frame_release(c->recent[--c->recent_count]);
  }
  for (;;) {
    size_t bytes = 0, oldest = c->count;
    for (size_t i = 0; i < c->count; i++) {
      size_t at = 0;
      while (at < count && !(kept[at] && frame_shows(kept[at], c->entries[i]))) {
        at++;
      }
      if (at < count) {
        continue;
      }
      bytes += texture_bytes(c->entries[i]);
      if (oldest == c->count ||
          c->serial - c->entries[i]->age > c->serial - c->entries[oldest]->age) {
        oldest = i;
      }
    }
    if (bytes <= budget) {
      return;
    }
    shared_release(c->entries[oldest]);
    c->entries[oldest] = c->entries[--c->count];
  }
}

uint64_t gpu_three_frame_serial(const GpuThreeFrame *frame) {
  return frame->serial;
}

GpuThreeFrame *gpu_three_frame(GpuThreeCache *cache, const Scene3d *src) {
  if (!cache || !src) {
    return NULL;
  }
  uint64_t hash = scene3d_frame_hash(src);
  GpuThreeFrame *frame = NULL;
  int at = 0;
  while (at < cache->recent_count && !frame) {
    GpuThreeFrame *f = cache->recent[at++];
    if (gpu_three_frame_usable(f) && f->hash == hash && f->width == src->width &&
        f->height == src->height) {
      frame = f;
    }
  }
  if (frame) {
    /* A stationary canvas can hit for many snapshots of an animated sibling.
     * Its assets are still in use when this canvas starts moving again. */
    const Snapshot *s = (const Snapshot *)frame->scene;
    for (size_t i = 0; i < s->shared_count; i++) {
      s->shared[i]->age = cache->serial;
    }
    memmove(cache->recent + 1, cache->recent, (at - 1) * sizeof *cache->recent);
  } else {
    frame = malloc(sizeof *frame);
    Scene3d *scene = frame ? gpu_three_snapshot(cache, src) : NULL;
    if (!scene) {
      free(frame);
      return NULL;
    }
    static uint64_t serial;
    *frame = (GpuThreeFrame){1, src->width, src->height, hash, ++serial, scene};
    if (cache->recent_count == RECENT_FRAMES) {
      gpu_three_frame_release(cache->recent[--cache->recent_count]);
    }
    memmove(cache->recent + 1, cache->recent,
            cache->recent_count++ * sizeof *cache->recent);
  }
  cache->recent[0] = frame;
  __atomic_add_fetch(&frame->references, 1, __ATOMIC_RELAXED);
  return frame;
}

GpuThreeFrame **gpu_three_shown_next(GpuThreeShown *shown, uint64_t canvas) {
  size_t at = shown->next;
  while (at < shown->count && shown->ids[at] != canvas) {
    at++;
  }
  if (at == shown->count) {
    GpuThreeFrame **frames = realloc(shown->frames, (at + 1) * sizeof *frames);
    if (!frames) {
      return NULL;
    }
    shown->frames = frames;
    uint64_t *ids = realloc(shown->ids, (at + 1) * sizeof *ids);
    if (!ids) {
      return NULL;
    }
    shown->ids = ids;
    frames[shown->count++] = NULL;
  }
  size_t to = shown->next++;
  GpuThreeFrame *frame = shown->frames[at];
  shown->frames[at] = shown->frames[to];
  shown->ids[at] = shown->ids[to];
  shown->frames[to] = frame;
  shown->ids[to] = canvas;
  return &shown->frames[to];
}

void gpu_three_shown_end(GpuThreeShown *shown) {
  while (shown->count > shown->next) {
    gpu_three_frame_release(shown->frames[--shown->count]);
  }
  shown->next = 0;
}
