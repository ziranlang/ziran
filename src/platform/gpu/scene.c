#include "follow.h"
#include "internal.h"
#include "../../ui/css/border.h"
#include "../../ui/css/gradient.h"
#include "../../ui/masks.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  float matrix[6];
  int clip_count;
  GpuClip clips[GPU_MAX_CLIPS];
} State;

typedef struct {
  int page, x, y, row;
} Atlas;

typedef struct {
  GpuImage *image;
  int x, y;
} Placement;

typedef struct {
  uint64_t id;
  int x, y;
} PlacementKey;

/* A page is the exact set of labels one capture placed, so a label whose text
 * keeps changing (a counter, a clock) makes a new page every time and the old
 * ones never match again. Keep only pages used by the last PAGE_FRAMES captures:
 * a state that toggles back (hover on, off, on) and pages prepared ahead of a
 * navigation still find theirs, while a counter keeps at most PAGE_FRAMES + 1
 * pages of dead text. The counter is shared by all windows and pictures: a busy
 * one ages an idle one's pages, which only costs a rebuild. */
enum { PAGE_ENTRIES = 64, PAGE_BYTES = 64 << 20, PAGE_FRAMES = 8 };

typedef struct {
  PlacementKey *list;
  size_t count;
  int height;
  uint64_t hash, used, frame;
  GpuImage *image;
} GlyphPage;

static struct {
  GlyphPage *entries;
  size_t count, capacity, bytes;
  uint64_t clock, frame;
  char lock;
} glyph_pages;

enum { RASTER_ENTRIES = 256, RASTER_BYTES = 32 << 20, RASTER_TILE = 512 };

enum { RasterShadow, RasterBox, RasterGradient };

typedef struct {
  int kind, w, h, radius;
  int pw, ph; /* the pixels of a box or gradient on the display */
  AppClip tile;
  float scale;
  unsigned long color;
  BoxShadow shadow;
  UiMaskBox box; /* that has the shadow */
  CssBorderPaint paint;
  int gradient_set;
  CssGradient gradient;
} RasterKey;

typedef struct {
  RasterKey key;
  GpuImage *image;
  size_t bytes;
  uint64_t used;
} Raster;

static struct {
  Raster *entries;
  size_t count, capacity, bytes;
  uint64_t clock;
  char lock;
} rasters;

static uint64_t image_ids, scene_ids;

enum {
  GLYPH_SLOTS = 256,
  SCENE_POOL = 4,
  SCENE_POOL_VERTICES = 65536,
  SCENE_POOL_BATCHES = 4096,
  SCENE_POOL_TEXTURES = 1024,
  SCENE_POOL_PLACED = 4096
};

static struct {
  GpuScene *entries[SCENE_POOL];
  size_t count;
  char lock;
} scene_pool;

struct GpuBuilder {
  GpuScene *scene;
  State state;
  char *error;
  size_t error_size;
  int failed;
  Atlas atlas[2], glyphs;
  Placement *placed;
  unsigned glyph_slot[GLYPH_SLOTS];
  int image_bucket[GPU_TEXTURE_BUCKETS];
  size_t placed_count, placed_capacity;
  State pushed[4];
  int push_count;
  uint64_t source;
  float pad; /* extra quad around the next shape, outside its bounds */
  const float
      *whole;     /* the box that the next quads are parts of, to smooth its edges */
  float sweep;    /* a ring's angle clockwise from the top, or 0 for all of it */
  float contrast; /* text kinds only */
  int split;      /* the next command starts a new batch */
  int moving;     /* open transforms the renderer moves on by itself */
  int sliding;    /* the same for contents that it moves by whole pixels */
  const AppSlide *slide;
  double fade[3]; /* now, when images start to appear and when they are there */
  int group_count;
  int groups[GPU_MAX_GROUPS];
  float alpha[GPU_MAX_GROUPS];
  float bounds[GPU_MAX_GROUPS][4];
};

static const float identity[6] = {1, 0, 0, 1, 0, 0};

static uint64_t hash(const unsigned char *, size_t);

static int fail(GpuBuilder *b, const char *s) {
  if (!b->failed && b->error_size) {
    snprintf(b->error, b->error_size, "%s", s);
  }
  b->failed = 1;
  return 0;
}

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

static void rgb(unsigned long c, float *o) {
  float a = c == STYLE_TRANSPARENT ? 0 : style_background_alpha(c) / 255.f;
  o[0] = ((c >> 16) & 255) / 255.f * a;
  o[1] = ((c >> 8) & 255) / 255.f * a;
  o[2] = (c & 255) / 255.f * a;
  o[3] = a;
}

static void rgba(uint32_t c, float *o) {
  float a = (c & 255) / 255.f;
  o[0] = ((c >> 24) & 255) / 255.f * a;
  o[1] = ((c >> 16) & 255) / 255.f * a;
  o[2] = ((c >> 8) & 255) / 255.f * a;
  o[3] = a;
}

static void state_copy(State *dst, const State *src) {
  memcpy(dst->matrix, src->matrix, sizeof dst->matrix);
  dst->clip_count = src->clip_count;
  if (src->clip_count) {
    memcpy(dst->clips, src->clips, (size_t)src->clip_count * sizeof(GpuClip));
  }
}

/* Most batches use just the viewport clip. Store only the clips they use,
 * in batch order. Moving a batch may change its clips independently. */
static int reserve_clips(GpuScene *s, int count) {
  size_t needed = s->clip_count + count;
  if (needed <= s->clip_capacity) {
    return 1;
  }
  if (!grow((void **)&s->clips, &s->clip_capacity, needed, sizeof *s->clips)) {
    return 0;
  }
  GpuClip *at = s->clips;
  for (size_t i = 0; i < s->batch_count; i++) {
    GpuBatch *batch = &s->batches[i];
    batch->clips = batch->clip_count ? at : NULL;
    at += batch->clip_count;
  }
  return 1;
}

static GpuBatch *batch_with_clips(GpuBuilder *b, int kind, int texture,
                                  const GpuClip *clips, int clip_count) {
  GpuScene *s = b->scene;
  GpuBatch *p = s->batch_count ? &s->batches[s->batch_count - 1] : NULL;
  int split = b->split;
  b->split = 0;
  if (!split && kind == GPU_DRAW && p && p->kind == GPU_DRAW &&
      p->clip_count == clip_count &&
      (!clip_count || !memcmp(p->clips, clips, (size_t)clip_count * sizeof(GpuClip)))) {
    if (texture < 0 || p->texture == texture) {
      return p;
    }
    if (p->texture < 0) {
      p->texture = texture;
      return p;
    }
  }
  if (!reserve_clips(s, clip_count) ||
      !grow((void **)&s->batches, &s->batch_capacity, s->batch_count + 1, sizeof *p)) {
    fail(b, "batch allocation failed");
    return NULL;
  }
  p = &s->batches[s->batch_count++];
  *p = (GpuBatch){.kind = kind,
                  .texture = texture,
                  .first = (int)s->vertex_count,
                  .clip_count = clip_count,
                  .dirty = 1};
  if (clip_count) {
    p->clips = s->clips + s->clip_count;
    memcpy(p->clips, clips, (size_t)clip_count * sizeof *clips);
    s->clip_count += clip_count;
  }
  return p;
}

static GpuBatch *batch(GpuBuilder *b, int kind, int texture) {
  return batch_with_clips(b, kind, texture, b->state.clips, b->state.clip_count);
}

static void include_bounds(float *area, const float *bounds) {
  for (int axis = 0; axis < 2; axis++) {
    area[axis] = fminf(area[axis], bounds[axis]);
    area[axis + 2] = fmaxf(area[axis + 2], bounds[axis + 2]);
  }
}

/* The two triangles share the diagonal between corners 1 and 2. */
static const int corner_vertex[4] = {0, 1, 2, 5};

static void quad_bounds(GpuScene *s, int first) {
  const GpuVertex *v = s->vertices + first;
  float *bounds = s->quads[first / 6].bounds;
  for (int axis = 0; axis < 2; axis++) {
    float low = v[0].position[axis], high = low;
    for (int i = 1; i < 4; i++) {
      float at = v[corner_vertex[i]].position[axis];
      low = fminf(low, at);
      high = fmaxf(high, at);
    }
    bounds[axis] = low;
    bounds[axis + 2] = high;
  }
}

static void place_quad(GpuVertex *v, const float *m, const float *edges,
                       const float *uv, GpuVertex style) {
  for (int i = 0; i < 4; i++) {
    int x = i & 1 ? 2 : 0, y = i & 2 ? 3 : 1;
    float px = edges[x], py = edges[y];
    style.position[0] = m[0] * px + m[2] * py + m[4];
    style.position[1] = m[1] * px + m[3] * py + m[5];
    style.local[0] = px;
    style.local[1] = py;
    style.uv[0] = uv[x];
    style.uv[1] = uv[y];
    v[corner_vertex[i]] = style;
  }
  v[3] = v[2];
  v[4] = v[1];
}

static int emit(GpuBuilder *b, const float *m, float x, float y, float w, float h,
                float radius, float border, float mode, const float *color,
                const float *uv) {
  GpuScene *s = b->scene;
  if (s->vertex_count > INT_MAX - 6) {
    return fail(b, "vertex limit exceeded");
  }
  if (!grow((void **)&s->vertices, &s->vertex_capacity, s->vertex_count + 6,
            sizeof(GpuVertex)) ||
      !grow((void **)&s->quads, &s->quad_capacity, s->vertex_count / 6 + 1,
            sizeof(GpuQuad))) {
    return fail(b, "vertex allocation failed");
  }
  int first = (int)s->vertex_count;
  s->vertex_count += 6;
  GpuQuad *q = &s->quads[first / 6];
  *q = (GpuQuad){.source = b->source};
  b->source = 0;
  float edges[4] = {x - b->pad, y - b->pad, x + (w + b->pad), y + (h + b->pad)};
  float r = fmaxf(0, fminf(radius, fminf(w, h) * .5f));
  GpuVertex style = {
      .box = {x, y, w, h},
      .params = {r, border, mode > 2 ? mode + (b->contrast + 1) / 32 : mode, b->sweep}};
  memcpy(style.color, color, sizeof style.color);
  if (b->whole) {
    memcpy(style.box, b->whole, sizeof style.box);
  }
  place_quad(s->vertices + first, m, edges, uv, style);
  quad_bounds(s, first);
  if (b->group_count) {
    include_bounds(b->bounds[b->group_count - 1], q->bounds);
  }
  return 1;
}

static int quad(GpuBuilder *b, int texture, float x, float y, float w, float h,
                float radius, float border, float mode, const float *color,
                const float *uv) {
  if (b->failed) {
    return 0;
  }
  if (!(isfinite(x) && isfinite(y) && isfinite(w) && isfinite(h) && isfinite(radius) &&
        isfinite(border))) {
    return fail(b, "non-finite geometry");
  }
  if (w <= 0 || h <= 0) {
    return 1;
  }
  GpuBatch *p = batch(b, GPU_DRAW, texture);
  if (!p || !emit(b, b->state.matrix, x, y, w, h, radius, border, mode, color, uv)) {
    return 0;
  }
  p->count += 6;
  return 1;
}

static int shifts_only(const GpuBuilder *b) {
  const float *m = b->state.matrix;
  return m[0] == 1 && m[1] == 0 && m[2] == 0 && m[3] == 1;
}

/* A solid color over the whole scene, below everything else, is what the scene is
 * cleared to. Clearing costs a GPU next to nothing; filling costs every pixel. */
static int becomes_background(GpuBuilder *b, float x, float y, float w, float h,
                              float radius, const float *color) {
  GpuScene *s = b->scene;
  const float *m = b->state.matrix;
  if (b->failed || s->batch_count || b->group_count || gpu_builder_moving(b) ||
      color[3] != 1 || s->background[3] != 1) {
    return 0;
  }
  /* Before the first draw even partial coverage blends the same opaque
   * color over itself. Clipping, rounding and pixel snapping cannot reveal
   * a different color underneath. Borders are emitted separately. */
  if (!memcmp(s->background, color, sizeof s->background) && isfinite(x) &&
      isfinite(y) && isfinite(w) && isfinite(h) && isfinite(radius)) {
    b->source = 0;
    return 1;
  }
  if (b->state.clip_count || !shifts_only(b) || radius > 0 ||
      !(x + m[4] <= 0 && y + m[5] <= 0) ||
      !(x + m[4] + w >= s->width && y + m[5] + h >= s->height)) {
    return 0;
  }
  memcpy(s->background, color, sizeof s->background);
  b->source = 0;
  return 1;
}

int gpu_builder_rect(GpuBuilder *b, float x, float y, float w, float h, float r,
                     float line, unsigned long color, unsigned long edge) {
  static const float uv[4] = {0, 0, 1, 1};
  float c[4];
  rgb(color, c);
  if (c[3] && !becomes_background(b, x, y, w, h, r, c) &&
      !quad(b, -1, x, y, w, h, r, 0, 0, c, uv)) {
    return 0;
  }
  rgb(edge, c);
  return line <= 0 || !c[3] || quad(b, -1, x, y, w, h, r, line, 0, c, uv);
}

int gpu_builder_round_fill(GpuBuilder *b, float x, float y, float w, float h, float r,
                           unsigned long color) {
  /* The smoothed edge reaches half a pixel past the shape, which a quad ending at
   * the bounds would cut off where the edge runs along them. A square box has none. */
  b->pad = r > 0;
  int ok = gpu_builder_rect(b, x, y, w, h, r, 0, color, 0);
  b->pad = 0;
  return ok;
}

static int gauge_ring(GpuBuilder *b, float radius, float line, unsigned long color) {
  return gpu_builder_rect(b, -radius, -radius, 2 * radius, 2 * radius, radius, line,
                          STYLE_TRANSPARENT, color);
}

static int gauge_marks(GpuBuilder *b, const RadialGauge *g, unsigned long ink) {
  float width = g->ticks <= 40 ? 3 : 2;
  int done = 1 + (int)((g->progress + .0001f) * (float)g->ticks);
  for (int i = 0; i < g->ticks; i++) {
    float angle = 2 * (float)M_PI * (float)i / (float)g->ticks;
    float turn[6] = {cosf(angle), sinf(angle), -sinf(angle), cosf(angle), 0, 0};
    int ok = gpu_builder_push(b, turn, NULL) &&
             gpu_builder_rect(b, -width / 2, 5 - g->radius, width, 10, 0, 0,
                              style_background_color(ink, i < done ? 235 : 96), 0);
    gpu_builder_pop(b);
    if (!ok) {
      return 0;
    }
  }
  return 1;
}

int gpu_builder_gauge(GpuBuilder *b, const RadialGauge *g, float x, float y, float w,
                      float h) {
  if (w <= 0 || h <= 0) {
    return 1;
  }
  unsigned long ink = g->ink & 0xffffff;
  float place[6] = {w / 300, 0, 0, h / 300, x + w / 2, y + h / 2};
  if (!gpu_builder_push(b, place, NULL)) {
    return 0;
  }
  /* Smoothed edges reach a pixel of the display past each shape. */
  b->pad = 300 / (fminf(w, h) * b->scene->capture.scale);
  int ok = gpu_builder_rect(
      b, -g->radius, -g->radius, 2 * g->radius, 2 * g->radius, g->radius, 0,
      style_background_color(g->face & 0xffffff, g->face >> 24), STYLE_TRANSPARENT);
  if (!radial_gauge_is_disc(g)) {
    ok = ok && gauge_ring(b, g->radius - 5, 10, style_background_color(ink, 30));
    if (g->progress > 0) {
      b->sweep = g->progress < 1 ? 2 * (float)M_PI * g->progress : 0;
      ok = ok && gauge_ring(b, g->radius - 5, 10, style_background_color(ink, 72));
      b->sweep = 0;
    }
    unsigned long rim = style_background_color(ink, 175);
    ok = ok && gauge_ring(b, g->radius - 14.5f, 1, rim) &&
         gauge_ring(b, g->radius - 4.5f, 1, rim) && gauge_marks(b, g, ink);
  }
  b->pad = 0;
  gpu_builder_pop(b);
  return ok;
}

static int texture_add(GpuBuilder *b, unsigned char *pixels, int w, int h, int mask) {
  GpuScene *s = b->scene;
  if (!grow((void **)&s->textures, &s->texture_capacity, s->texture_count + 1,
            sizeof(GpuTexture))) {
    free(pixels);
    fail(b, "texture allocation failed");
    return -1;
  }
  s->textures[s->texture_count] =
      (GpuTexture){.pixels = pixels, .width = w, .height = h, .mask = mask};
  return (int)s->texture_count++;
}

/* Keep one reference per image in paint order. Use indices so that growing
 * the texture array cannot invalidate a bucket during a long capture. */
static int image_texture(GpuBuilder *b, GpuImage *image) {
  GpuScene *s = b->scene;
  int *head = &b->image_bucket[image->id % GPU_TEXTURE_BUCKETS];
  for (int i = *head; i; i = s->textures[i - 1].next) {
    if (s->textures[i - 1].image == image) {
      return i - 1;
    }
  }
  int id = texture_add(b, NULL, image->width, image->height, image->mask);
  if (id >= 0) {
    gpu_image_retain(image);
    GpuTexture *t = &s->textures[id];
    t->image = image;
    t->id = image->id;
    t->next = *head;
    *head = id + 1;
  }
  return id;
}

static int pixels_ok(const GpuPixels *p) {
  return p && p->pixels && p->width > 0 && p->height > 0 && p->width <= 16384 &&
         p->height <= 16384 && p->stride >= (size_t)p->width * gpu_pixel_bytes(p->mask);
}

static int pixels_valid(GpuBuilder *b, const GpuPixels *p) {
  return (pixels_ok(p) && p->mask <= GPU_MASK) || fail(b, "invalid texture pixels");
}

static unsigned char *pixels_copy(const GpuPixels *p) {
  size_t stride = (size_t)p->width * gpu_pixel_bytes(p->mask);
  unsigned char *copy = malloc(stride * p->height);
  if (copy) {
    for (int y = 0; y < p->height; y++) {
      memcpy(copy + y * stride, p->pixels + y * p->stride, stride);
    }
  }
  return copy;
}

static void fix_uv(GpuScene *s, int page, int height) {
  for (size_t i = 0; i < s->batch_count; i++) {
    const GpuBatch *g = &s->batches[i];
    if (g->kind == GPU_DRAW && g->texture == page) {
      for (int j = g->first; j < g->first + g->count; j++) {
        s->vertices[j].uv[1] /= height;
      }
    }
  }
}

static void page_close(GpuBuilder *b, Atlas *a) {
  if (a->page < 0) {
    return;
  }
  GpuScene *s = b->scene;
  GpuTexture *t = &s->textures[a->page];
  int height = a->y + a->row;
  unsigned char *p =
      realloc(t->pixels, (size_t)GPU_ATLAS_EDGE * height * gpu_pixel_bytes(t->mask));
  if (p) {
    t->pixels = p;
  }
  t->height = height;
  fix_uv(s, a->page, height);
  a->page = -1;
}

static void blit(unsigned char *page, int c, int x, int y, const GpuPixels *p) {
  size_t pitch = (size_t)GPU_ATLAS_EDGE * c, span = (size_t)p->width * c;
  for (int row = -1; row <= p->height; row++) {
    int from = row < 0 ? 0 : row < p->height ? row : p->height - 1;
    const unsigned char *in = p->pixels + (size_t)from * p->stride;
    unsigned char *out = page + (size_t)(y + 1 + row) * pitch + (size_t)x * c;
    memcpy(out, in, c);
    memcpy(out + c, in, span);
    memcpy(out + c + span, in + span - c, c);
  }
}

static int shelf(Atlas *a, int w, int h) {
  if (a->page >= 0 && a->x + w > GPU_ATLAS_EDGE) {
    a->x = 0;
    a->y += a->row;
    a->row = 0;
  }
  return a->page >= 0 && a->y + h <= GPU_ATLAS_EDGE;
}

static void advance(Atlas *a, int w, int h, int *x, int *y) {
  *x = a->x + 1;
  *y = a->y + 1;
  a->x += w;
  if (h > a->row) {
    a->row = h;
  }
}

static int atlas_place(GpuBuilder *b, const GpuPixels *p, int *x, int *y) {
  Atlas *a = &b->atlas[p->mask ? 1 : 0];
  int w = p->width + 2, h = p->height + 2, c = p->mask ? 1 : 4;
  if (!shelf(a, w, h)) {
    page_close(b, a);
    unsigned char *page = calloc((size_t)GPU_ATLAS_EDGE * GPU_ATLAS_EDGE, c);
    if (!page) {
      fail(b, "atlas allocation failed");
      return -1;
    }
    a->page = texture_add(b, page, GPU_ATLAS_EDGE, GPU_ATLAS_EDGE, p->mask != 0);
    if (a->page < 0) {
      return -1;
    }
    a->x = a->y = a->row = 0;
  }
  blit(b->scene->textures[a->page].pixels, c, a->x, a->y, p);
  advance(a, w, h, x, y);
  return a->page;
}

static void pages_lock(void) {
  while (__atomic_test_and_set(&glyph_pages.lock, __ATOMIC_ACQUIRE)) {
  }
}

static void pages_unlock(void) {
  __atomic_clear(&glyph_pages.lock, __ATOMIC_RELEASE);
}

static GpuImage *page_find(const PlacementKey *list, size_t count, int height,
                           uint64_t h) {
  GpuImage *image = NULL;
  pages_lock();
  for (size_t i = 0; i < glyph_pages.count && !image; i++) {
    GlyphPage *page = &glyph_pages.entries[i];
    if (page->hash == h && page->count == count && page->height == height &&
        !memcmp(page->list, list, count * sizeof *list)) {
      page->used = ++glyph_pages.clock;
      page->frame = glyph_pages.frame;
      image = page->image;
      gpu_image_retain(image);
    }
  }
  pages_unlock();
  return image;
}

/* Under the lock. Moves the last entry into slot I. */
static void page_drop(size_t i) {
  GlyphPage *old = &glyph_pages.entries[i];
  glyph_pages.bytes -= (size_t)old->image->width * old->image->height *
                       gpu_pixel_bytes(old->image->mask);
  gpu_image_release(old->image);
  free(old->list);
  *old = glyph_pages.entries[--glyph_pages.count];
}

static void page_store(const PlacementKey *list, size_t count, int height, uint64_t h,
                       GpuImage *image) {
  size_t bytes = (size_t)image->width * image->height * gpu_pixel_bytes(image->mask);
  PlacementKey *copy = malloc(count * sizeof *copy);
  if (!copy) {
    return;
  }
  memcpy(copy, list, count * sizeof *copy);
  pages_lock();
  for (size_t i = glyph_pages.count; i-- > 0;) {
    if (glyph_pages.entries[i].frame + PAGE_FRAMES < glyph_pages.frame) {
      page_drop(i);
    }
  }
  while (glyph_pages.count && (glyph_pages.count == PAGE_ENTRIES ||
                               glyph_pages.bytes + bytes > PAGE_BYTES)) {
    size_t oldest = 0;
    for (size_t i = 1; i < glyph_pages.count; i++) {
      if (glyph_pages.entries[i].used < glyph_pages.entries[oldest].used) {
        oldest = i;
      }
    }
    page_drop(oldest);
  }
  if (grow((void **)&glyph_pages.entries, &glyph_pages.capacity, glyph_pages.count + 1,
           sizeof(GlyphPage))) {
    gpu_image_retain(image);
    glyph_pages.entries[glyph_pages.count++] = (GlyphPage){
        copy, count, height, h, ++glyph_pages.clock, glyph_pages.frame, image};
    glyph_pages.bytes += bytes;
    copy = NULL;
  }
  pages_unlock();
  free(copy);
}

static GpuImage *image_wrap(unsigned char *, int, int, int);

static void glyph_page_close(GpuBuilder *b) {
  Atlas *a = &b->glyphs;
  if (a->page < 0) {
    return;
  }
  GpuScene *s = b->scene;
  int height = a->y + a->row;
  PlacementKey *list = NULL;
  if (!b->failed &&
      grow(&s->glyph_keys, &s->glyph_keys_capacity, b->placed_count, sizeof *list)) {
    list = s->glyph_keys;
  }
  uint64_t h = 14695981039346656037ull ^ (uint64_t)height;
  for (size_t i = 0; list && i < b->placed_count; i++) {
    const Placement *p = &b->placed[i];
    list[i] = (PlacementKey){p->image->id, p->x, p->y};
    uint64_t words[2] = {p->image->id, (uint64_t)(unsigned)p->x << 32 | (unsigned)p->y};
    for (int k = 0; k < 2; k++) {
      h = (h ^ words[k]) * 0x100000001b3ull;
      h ^= h >> 29;
    }
  }
  GpuImage *page = list ? page_find(list, b->placed_count, height, h) : NULL;
  if (list && !page) {
    int mask = s->textures[a->page].mask, bytes = (int)gpu_pixel_bytes(mask);
    unsigned char *pixels = calloc((size_t)GPU_ATLAS_EDGE * height, bytes);
    for (size_t i = 0; pixels && i < b->placed_count; i++) {
      const Placement *p = &b->placed[i];
      GpuPixels pixels_in = {p->image->pixels, p->image->width, p->image->height,
                             (size_t)p->image->width * bytes, mask};
      blit(pixels, bytes, p->x, p->y, &pixels_in);
    }
    page = image_wrap(pixels, GPU_ATLAS_EDGE, height, mask);
    if (page) {
      page_store(list, b->placed_count, height, h, page);
    }
  }
  for (size_t i = 0; i < b->placed_count; i++) {
    gpu_image_release(b->placed[i].image);
  }
  b->placed_count = 0;
  if (!page) {
    fail(b, "glyph page composition failed");
  } else {
    GpuTexture *t = &s->textures[a->page];
    t->height = height;
    t->glyph_page = 1;
    t->mask = page->mask;
    t->id = page->id;
    t->image = page;
    fix_uv(s, a->page, height);
  }
  a->page = -1;
}

static uint64_t pixels_hash(const GpuPixels *p) {
  size_t span = (size_t)p->width * (p->mask ? 1 : 4);
  uint64_t h = (uint64_t)p->width << 32 | (unsigned)p->height;
  for (int y = 0; y < p->height; y++) {
    h = (h * 0x9e3779b97f4a7c15ull) ^ hash(p->pixels + (size_t)y * p->stride, span);
  }
  return h;
}

/* Oversized images keep one persistent texture per content hash, so an
 * unchanged frame needs no copy or GL upload; the renderer already reuses GL
 * textures by image id. The hash always comes from the pixels: a buffer freed
 * and reallocated at the same address can hold different content. */
typedef struct {
  uint64_t hash;
  int width, height, mask, used;
  GpuImage *image;
} CachedTexture;

static GpuImage *cached_texture_image(uint64_t hash, const GpuPixels *p) {
  static CachedTexture entries[32];
  static unsigned clock;
  int free_at = -1, old_at = 0;
  GpuImage *found = NULL;
  pages_lock();
  for (int i = 0; i < 32; i++) {
    if (entries[i].image && entries[i].hash == hash && entries[i].width == p->width &&
        entries[i].height == p->height && entries[i].mask == (p->mask != 0)) {
      entries[i].used = ++clock;
      gpu_image_retain(entries[i].image);
      found = entries[i].image;
      break;
    }
    if (free_at < 0 && !entries[i].image) {
      free_at = i;
    }
    if (entries[i].used < entries[old_at].used) {
      old_at = i;
    }
  }
  pages_unlock();
  if (found) {
    return found;
  }
  GpuImage *made = gpu_image_create(p);
  if (!made) {
    return NULL;
  }
  pages_lock();
  for (int i = 0; i < 32 && !found; i++) {
    if (entries[i].image && entries[i].hash == hash && entries[i].width == p->width &&
        entries[i].height == p->height && entries[i].mask == (p->mask != 0)) {
      found = entries[i].image;
    }
  }
  if (found) {
    gpu_image_retain(found);
    pages_unlock();
    gpu_image_release(made);
    return found;
  }
  int at = free_at >= 0 ? free_at : old_at;
  if (entries[at].image) {
    gpu_image_release(entries[at].image);
  }
  entries[at] =
      (CachedTexture){hash, p->width, p->height, p->mask != 0, (int)(clock + 1), made};
  clock++;
  gpu_image_retain(made);
  pages_unlock();
  return made;
}

static int atlas_quad(GpuBuilder *b, const GpuPixels *p, float x, float y, float w,
                      float h, float radius, const float *color, const float *uv) {
  int tx, ty, page = atlas_place(b, p, &tx, &ty);
  if (page < 0) {
    return 0;
  }
  b->source = pixels_hash(p);
  float mapped[4] = {(tx + uv[0] * p->width) / GPU_ATLAS_EDGE, ty + uv[1] * p->height,
                     (tx + uv[2] * p->width) / GPU_ATLAS_EDGE, ty + uv[3] * p->height};
  return quad(b, page, x, y, w, h, radius, 0, p->mask ? 2 : 1, color, mapped);
}

int gpu_builder_texture_uv(GpuBuilder *b, const GpuPixels *p, float x, float y, float w,
                           float h, float r, uint32_t tint, float u0, float v0,
                           float u1, float v1) {
  if (b->failed || !pixels_valid(b, p)) {
    return 0;
  }
  if (!(w > 0 && h > 0)) {
    return isfinite(w) && isfinite(h) ? 1 : fail(b, "non-finite geometry");
  }
  float c[4], uv[4] = {u0, v0, u1, v1};
  rgba(tint, c);
  if (p->width <= GPU_ATLAS_EDGE - 2 && p->height <= GPU_ATLAS_ITEM) {
    return atlas_quad(b, p, x, y, w, h, r, c, uv);
  }
  uint64_t hash = pixels_hash(p);
  GpuImage *image = cached_texture_image(hash, p);
  if (!image) {
    return fail(b, "texture allocation failed");
  }
  int id = image_texture(b, image);
  gpu_image_release(image);
  if (id < 0) {
    return 0;
  }
  b->source = hash;
  return quad(b, id, x, y, w, h, r, 0, p->mask ? 2 : 1, c, uv);
}

int gpu_builder_texture(GpuBuilder *b, const GpuPixels *p, float x, float y, float w,
                        float h, float r, uint32_t tint) {
  return gpu_builder_texture_uv(b, p, x, y, w, h, r, tint, 0, 0, 1, 1);
}

static int row_empty(const unsigned char *row, int from, int to) {
  for (int x = from; x < to; x++) {
    uint32_t pixel;
    memcpy(&pixel, row + (size_t)x * 4, sizeof pixel);
    if (pixel) {
      return 0;
    }
  }
  return 1;
}

/* Finds the part of a color image that isn't empty. Reads the empty border only. */
static void find_seen(GpuImage *image) {
  int w = image->width, top = 0, bottom = image->height, left = 0, right = w;
  if (!image->mask) {
    size_t stride = (size_t)w * 4;
    while (top < bottom && row_empty(image->pixels + top * stride, 0, w)) {
      top++;
    }
    while (bottom > top && row_empty(image->pixels + (bottom - 1) * stride, 0, w)) {
      bottom--;
    }
    left = w;
    right = 0;
    for (int y = top; y < bottom; y++) {
      const unsigned char *row = image->pixels + y * stride;
      int x = 0;
      while (x < left && row_empty(row, x, x + 1)) {
        x++;
      }
      left = x;
      x = w;
      while (x > right && row_empty(row, x - 1, x)) {
        x--;
      }
      right = x;
    }
  }
  image->seen[0] = left;
  image->seen[1] = top;
  image->seen[2] = right;
  image->seen[3] = bottom;
}

static GpuImage *image_wrap(unsigned char *pixels, int w, int h, int mask) {
  GpuImage *image = pixels ? malloc(sizeof *image) : NULL;
  if (!image) {
    free(pixels);
    return NULL;
  }
  *image = (GpuImage){.pixels = pixels,
                      .width = w,
                      .height = h,
                      .mask = mask,
                      .references = 1,
                      .id = __atomic_add_fetch(&image_ids, 1, __ATOMIC_RELAXED)};
  find_seen(image);
  return image;
}

GpuImage *gpu_image_create(const GpuPixels *p) {
  return pixels_ok(p) ? image_wrap(pixels_copy(p), p->width, p->height, p->mask) : NULL;
}

GpuImage *gpu_image_take(unsigned char *pixels, int width, int height, int mask) {
  GpuPixels p = {pixels, width, height, (size_t)width * gpu_pixel_bytes(mask), mask};
  if (!pixels_ok(&p)) {
    free(pixels);
    return NULL;
  }
  return image_wrap(pixels, width, height, mask);
}

void gpu_image_renewable(GpuImage *image) {
  if (image) {
    image->renewable = 1;
  }
}

int gpu_image_usable(const GpuImage *image) {
  return image && !__atomic_load_n(&image->lost, __ATOMIC_ACQUIRE);
}

int gpu_scene_usable(const GpuScene *s) {
  for (size_t i = 0; s && i < s->texture_count; i++) {
    if (s->textures[i].image && !gpu_image_usable(s->textures[i].image)) {
      return 0;
    }
  }
  return s != NULL;
}

int gpu_picture_reduction(const AppImage *source, int w, int h) {
  /* Parts of a sheet are given in its own pixels, and a mask is drawn with them. */
  int part = source->sx || source->sy || source->sw || source->sh;
  if (part || (source->tinted && !source->html) || source->w <= 0 || source->h <= 0) {
    return 1;
  }
  int whole = source->object_fit == OBJECT_CONTAIN ||
              (source->resource < 0 && source->object_fit != OBJECT_COVER);
  int scale = 1;
  for (;;) {
    int wide = w / (scale * 2) >= source->w, high = h / (scale * 2) >= source->h;
    if (whole ? !wide && !high : !wide || !high) {
      return scale;
    }
    /* Powers of two also prepare the picture for smooth sampling. */
    scale *= 2;
  }
}

int gpu_image_width(const GpuImage *image) {
  return image ? image->width : 0;
}

int gpu_image_height(const GpuImage *image) {
  return image ? image->height : 0;
}

void gpu_image_retain(GpuImage *image) {
  if (image) {
    __atomic_add_fetch(&image->references, 1, __ATOMIC_RELAXED);
  }
}

void gpu_image_release(GpuImage *image) {
  if (image && !__atomic_sub_fetch(&image->references, 1, __ATOMIC_ACQ_REL)) {
    free(image->fragment);
    free(image->pixels);
    free(image);
  }
}

/* Shrinks one side of an image, AT to AT + SIZE showing U0 to U1, to its pixels FIRST
 * to LAST of COUNT. The margin leaves room for smoothing and a soft edge. MOVE is
 * where the side lies on the target, or NAN if that isn't upright. */
static void trim(float *at, float *size, float *u0, float *u1, int first, int last,
                 int count, float scale, float move) {
  float texel = *size / ((*u1 - *u0) * count);
  float origin = *at - *u0 * count * texel, margin = texel + 2 / scale;
  float from = origin + first * texel - margin, to = origin + last * texel + margin;
  if (isfinite(move)) {
    from = floorf((from + move) * scale) / scale - move;
    to = ceilf((to + move) * scale) / scale - move;
  }
  from = fmaxf(from, *at);
  to = fminf(to, *at + *size);
  float step = (*u1 - *u0) / *size;
  *u1 = to < *at + *size ? *u0 + (to - *at) * step : *u1;
  *u0 = from > *at ? *u0 + (from - *at) * step : *u0;
  *at = from;
  *size = to - from;
}

void gpu_builder_fade(GpuBuilder *b, double now, double from, double to) {
  b->fade[0] = now;
  b->fade[1] = from;
  b->fade[2] = to;
}

static int fade_apply(GpuScene *s, GpuFade *f, double time) {
  float opacity = (float)fmin(1, fmax(0, (time - f->from) / (f->to - f->from)));
  if (f->out) {
    opacity = 1 - opacity;
  }
  if (opacity == f->opacity) {
    return 0;
  }
  f->opacity = opacity;
  s->batches[f->batch].dirty = 1;
  for (int v = f->first; v < f->first + f->count; v++) {
    for (int k = 0; k < 4; k++) {
      s->vertices[v].color[k] = f->color[k] * opacity;
    }
  }
  return 1;
}

/* All vertices emitted since FIRST share one premultiplied color. */
static int fade_vertices(GpuBuilder *b, size_t first, double now, double from,
                         double to, int out) {
  GpuScene *s = b->scene;
  GpuFade f = {.first = (int)first,
               .count = (int)(s->vertex_count - first),
               .from = from,
               .to = to,
               .out = out,
               .opacity = 1};
  if (!f.count || !(f.to > f.from)) {
    return 1;
  }
  if (!grow((void **)&s->fades, &s->fade_capacity, s->fade_count + 1,
            sizeof *s->fades)) {
    return fail(b, "fade allocation failed");
  }
  /* Each image or scrollbar emits one quad, possibly joining a batch. */
  f.batch = (int)s->batch_count - 1;
  memcpy(f.color, s->vertices[first].color, sizeof f.color);
  s->time = fmax(s->time, now); /* it has none while nothing else moves */
  fade_apply(s, &f, s->time);
  s->fades[s->fade_count++] = f;
  return 1;
}

int gpu_builder_image(GpuBuilder *b, GpuImage *image, float x, float y, float w,
                      float h, float r, uint32_t tint, float u0, float v0, float u1,
                      float v1) {
  if (b->failed) {
    return 0;
  }
  if (!image) {
    return fail(b, "invalid GPU image");
  }
  if (!(w > 0 && h > 0)) {
    return isfinite(w) && isfinite(h) ? 1 : fail(b, "non-finite geometry");
  }
  const int *seen = image->seen;
  /* Large pictures often are a small figure on nothing. Draw only the figure. */
  if (!image->mask && !(r > 0) && u1 > u0 && v1 > v0 && isfinite(x) && isfinite(y) &&
      isfinite(w) && isfinite(h) &&
      (double)(seen[2] - seen[0]) * (seen[3] - seen[1]) <
          .75 * image->width * image->height) {
    if (seen[2] <= seen[0]) {
      return 1;
    }
    float scale = b->scene->capture.scale;
    const float *m = b->state.matrix;
    int upright = shifts_only(b);
    trim(&x, &w, &u0, &u1, seen[0], seen[2], image->width, scale, upright ? m[4] : NAN);
    trim(&y, &h, &v0, &v1, seen[1], seen[3], image->height, scale,
         upright ? m[5] : NAN);
    if (!(w > 0 && h > 0)) {
      return 1; /* the source part lies in the empty border */
    }
  }
  int id = image_texture(b, image);
  if (id < 0) {
    return 0;
  }
  float c[4], uv[4] = {u0, v0, u1, v1};
  rgba(tint, c);
  b->source = image->id;
  size_t first = b->scene->vertex_count;
  return quad(b, id, x, y, w, h, r, 0, image->mask + 1, c, uv) &&
         fade_vertices(b, first, b->fade[0], b->fade[1], b->fade[2], 0);
}

int gpu_builder_align(const GpuBuilder *b, float *x, float *y) {
  const float *m = b->state.matrix;
  float scale = b->scene->capture.scale;
  if (!shifts_only(b)) {
    return 0;
  }
  *x = roundf((*x + m[4]) * scale) / scale - m[4];
  *y = roundf((*y + m[5]) * scale) / scale - m[5];
  return 1;
}

/* How far BOX, left, top, right and bottom, lies from a box with these corners. */
static float gap(const float *box, const float corners[4][2], float w, float h) {
  float lo[2] = {INFINITY, INFINITY}, hi[2] = {-INFINITY, -INFINITY};
  for (int i = 0; i < 4; i++) {
    for (int k = 0; k < 2; k++) {
      lo[k] = fminf(lo[k], corners[i][k]);
      hi[k] = fmaxf(hi[k], corners[i][k]);
    }
  }
  return fmaxf(fmaxf(box[0] - hi[0], lo[0] - box[2]) / w,
               fmaxf(box[1] - hi[1], lo[1] - box[3]) / h);
}

float gpu_builder_distance(const GpuBuilder *b, float x, float y, float w, float h) {
  const GpuScene *s = b->scene;
  const float *m = b->state.matrix;
  float box[4] = {INFINITY, INFINITY, -INFINITY, -INFINITY};
  for (int i = 0; i < 4; i++) {
    float px = i & 1 ? x + w : x, py = i & 2 ? y + h : y;
    float at[2] = {m[0] * px + m[2] * py + m[4], m[1] * px + m[3] * py + m[5]};
    for (int k = 0; k < 2; k++) {
      box[k] = fminf(box[k], at[k]);
      box[k + 2] = fmaxf(box[k + 2], at[k]);
    }
  }
  float sw = (float)s->width, sh = (float)s->height;
  const float window[4][2] = {{0, 0}, {sw, 0}, {0, sh}, {sw, sh}};
  float distance = fmaxf(0, gap(box, window, sw, sh));
  for (int i = 0; i < b->state.clip_count; i++) {
    const GpuClip *c = &b->state.clips[i];
    float d = c->inverse[0] * c->inverse[3] - c->inverse[1] * c->inverse[2];
    if (!d || c->box[2] <= 0 || c->box[3] <= 0) {
      distance = fmaxf(distance, .001f); /* nothing shows, wherever it lies */
      continue;
    }
    float corners[4][2];
    for (int k = 0; k < 4; k++) {
      float px = c->box[0] + (k & 1 ? c->box[2] : 0) - c->inverse[4];
      float py = c->box[1] + (k & 2 ? c->box[3] : 0) - c->inverse[5];
      corners[k][0] = (c->inverse[3] * px - c->inverse[2] * py) / d;
      corners[k][1] = (c->inverse[0] * py - c->inverse[1] * px) / d;
    }
    distance = fmaxf(distance, gap(box, corners, sw, sh));
  }
  return distance;
}

int gpu_builder_moving(const GpuBuilder *b) {
  return b->moving > 0 || b->sliding;
}

const AppSlide *gpu_builder_slide(const GpuBuilder *b) {
  return b->slide;
}

float gpu_builder_scale(const GpuBuilder *b) {
  const float *m = b->state.matrix;
  return fmaxf(hypotf(m[0], m[1]), hypotf(m[2], m[3]));
}

int gpu_builder_text_kind(const GpuBuilder *b) {
  return shifts_only(b) && !b->moving && !b->group_count && b->scene->background[3] == 1
             ? GPU_TEXT_SUBPIXEL
             : GPU_TEXT_GRAY;
}

int gpu_builder_text_colors(GpuBuilder *b, GpuImage *colors, unsigned long color,
                            float x, float y, float w, float h, float u0, float v0,
                            float u1, float v1) {
  unsigned alpha = color == STYLE_TRANSPARENT ? 0 : style_background_alpha(color);
  return gpu_builder_image(b, colors, x, y, w, h, 0, 0xffffff00u | alpha, u0, v0, u1,
                           v1);
}

int gpu_builder_text_image(GpuBuilder *b, GpuImage *mask, float x, float y, float w,
                           float h, unsigned long color, float contrast, float u0,
                           float v0, float u1, float v1) {
  if (b->failed) {
    return 0;
  }
  if (!mask || mask->mask < GPU_TEXT_GRAY || !(contrast >= 0 && contrast < 30)) {
    return fail(b, "text needs a text mask and a contrast below 30");
  }
  if (mask->mask == GPU_TEXT_SUBPIXEL &&
      gpu_builder_text_kind(b) != GPU_TEXT_SUBPIXEL) {
    return fail(b, "subpixel text needs an opaque, unrotated target");
  }
  b->contrast = contrast;
  int ok = gpu_builder_glyph_image(b, mask, x, y, w, h, color, u0, v0, u1, v1);
  b->contrast = 0;
  return ok;
}

int gpu_builder_glyph_image(GpuBuilder *b, GpuImage *mask, float x, float y, float w,
                            float h, unsigned long color, float u0, float v0, float u1,
                            float v1) {
  if (b->failed) {
    return 0;
  }
  if (!mask || !mask->mask) {
    return fail(b, "glyph image must be a mask");
  }
  if (!(w > 0 && h > 0)) {
    return isfinite(w) && isfinite(h) ? 1 : fail(b, "non-finite geometry");
  }
  float c[4];
  rgb(color, c);
  if (mask->width > GPU_ATLAS_EDGE - 2 || mask->height > GPU_ATLAS_EDGE - 2) {
    uint32_t tint = (uint32_t)(color & 0xffffffu) << 8 |
                    (color == STYLE_TRANSPARENT ? 0 : style_background_alpha(color));
    return gpu_builder_image(b, mask, x, y, w, h, 0, tint, u0, v0, u1, v1);
  }
  /* Android supplies cached label masks. Keep one placement per repeated mask
   * on the open page. A collision or a page change is harmless since we check
   * the current page's retained image before using its coordinates. */
  unsigned *slot = &b->glyph_slot[mask->id % GLYPH_SLOTS];
  int tx, ty;
  Atlas *a = &b->glyphs;
  if (*slot < b->placed_count && b->placed[*slot].image == mask) {
    tx = b->placed[*slot].x + 1;
    ty = b->placed[*slot].y + 1;
  } else {
    int pw = mask->width + 2, ph = mask->height + 2;
    int bytes = (int)gpu_pixel_bytes(mask->mask);
    if (!shelf(a, pw, ph) ||
        gpu_pixel_bytes(b->scene->textures[a->page].mask) != (size_t)bytes) {
      glyph_page_close(b);
      if (b->failed) {
        return 0;
      }
      a->page = texture_add(b, NULL, GPU_ATLAS_EDGE, GPU_ATLAS_EDGE, mask->mask);
      if (a->page < 0) {
        return 0;
      }
      a->x = a->y = a->row = 0;
    }
    if (!grow((void **)&b->placed, &b->placed_capacity, b->placed_count + 1,
              sizeof *b->placed)) {
      return fail(b, "glyph placement allocation failed");
    }
    gpu_image_retain(mask);
    *slot = (unsigned)b->placed_count;
    b->placed[b->placed_count++] = (Placement){mask, a->x, a->y};
    advance(a, pw, ph, &tx, &ty);
  }
  float uv[4] = {(tx + u0 * mask->width) / GPU_ATLAS_EDGE, ty + v0 * mask->height,
                 (tx + u1 * mask->width) / GPU_ATLAS_EDGE, ty + v1 * mask->height};
  /* A new label can move every following mask on the page. Identify this
   * sample by its immutable mask and original crop, before atlas packing. */
  const float crop[4] = {u0, v0, u1, v1};
  b->source = mask->id ^ hash((const unsigned char *)crop, sizeof crop);
  return quad(b, a->page, x, y, w, h, 0, 0, mask->mask + 1, c, uv);
}

int gpu_builder_glyph(GpuBuilder *b, const GpuPixels *p, float x, float y,
                      unsigned long color) {
  static const float uv[4] = {0, 0, 1, 1};
  if (b->failed) {
    return 0;
  }
  if (!p || !p->mask) {
    return fail(b, "glyph must be a mask");
  }
  if (p->width <= 0 || p->height <= 0) {
    return 1;
  }
  if (!pixels_valid(b, p)) {
    return 0;
  }
  if (p->width > GPU_ATLAS_EDGE - 2 || p->height > GPU_ATLAS_EDGE - 2) {
    return fail(b, "glyph exceeds atlas page");
  }
  float c[4];
  rgb(color, c);
  return atlas_quad(b, p, x, y, p->width, p->height, 0, c, uv);
}

static void snap_box(const GpuBuilder *b, float x, float y, float w, float h,
                     float at[4], int *pw, int *ph);

static int clip(GpuBuilder *b, float x, float y, float w, float h, float r, int kind) {
  if (b->state.clip_count == GPU_MAX_CLIPS) {
    return fail(b, "clip nesting exceeds GPU_MAX_CLIPS");
  }
  GpuClip *c = &b->state.clips[b->state.clip_count++];
  float *m = b->state.matrix;
  double d = app_transform_determinant(m);
  if (!d) {
    memset(c, 0, sizeof *c);
    c->box[2] = c->box[3] = -1;
    return 1;
  }
  c->inverse[0] = m[3] / d;
  c->inverse[1] = -m[1] / d;
  c->inverse[2] = -m[2] / d;
  c->inverse[3] = m[0] / d;
  c->inverse[4] = -(c->inverse[0] * m[4] + c->inverse[2] * m[5]);
  c->inverse[5] = -(c->inverse[1] * m[4] + c->inverse[3] * m[5]);
  c->box[0] = x;
  c->box[1] = y;
  c->box[2] = w;
  c->box[3] = h;
  if (kind != 2 && b->scene->capture.scale != 1) {
    int across, down;
    snap_box(b, x, y, w, h, c->box, &across, &down); /* where the clipping box is */
  }
  c->radius = fmaxf(0, fminf(r, fminf(w, h) * .5f));
  c->kind = kind;
  return 1;
}

int gpu_builder_push(GpuBuilder *b, const float *transform, const AppClip *area) {
  if (b->failed) {
    return 0;
  }
  if (b->push_count == (int)(sizeof b->pushed / sizeof *b->pushed)) {
    return fail(b, "builder state nesting exceeded");
  }
  state_copy(&b->pushed[b->push_count++], &b->state);
  if (transform) {
    float outer[6];
    memcpy(outer, b->state.matrix, sizeof outer);
    app_transform_multiply(outer, transform, b->state.matrix);
  }
  return !area || clip(b, area->x, area->y, area->w, area->h, 0, 0);
}

void gpu_builder_pop(GpuBuilder *b) {
  if (b->push_count) {
    state_copy(&b->state, &b->pushed[--b->push_count]);
  }
}

/* Intersect one rounded box per curved corner. Extend the two opposite
 * sides past the shape so only the selected arc can cut into its bounds.
 * Scaling the inverse maps an elliptical arc to the circular box primitive
 * shared by the CPU rasterizer and GPU shaders. */
static int corner_clips(GpuBuilder *b, const AppShape *s) {
  for (int i = 0; i < 4; i++) {
    float rx = s->corners[2 * i], ry = s->corners[2 * i + 1];
    if (rx <= 0 || ry <= 0) {
      continue;
    }
    int right = i == 1 || i == 2, bottom = i >= 2;
    float x = s->x - (right ? rx : 0), y = s->y - (bottom ? ry : 0);
    if (!clip(b, x, y, s->w + rx, s->h + ry, fminf(rx, ry), 1)) {
      return 0;
    }
    if (rx == ry) {
      continue;
    }
    GpuClip *c = &b->state.clips[b->state.clip_count - 1];
    /* Cross-multiply the axes with a shared power-of-two divisor. This
     * keeps integer tangents exact even for ratios such as 9/20. */
    int exponent;
    frexpf(fmaxf(rx, ry), &exponent);
    float factors[2] = {ldexpf(ry, 1 - exponent), ldexpf(rx, 1 - exponent)};
    c->radius = rx * factors[0];
    for (int axis = 0; axis < 2; axis++) {
      float scale = factors[axis];
      if (scale != 1) {
        for (int j = axis; j < 6; j += 2) {
          c->inverse[j] *= scale;
        }
        c->box[axis] *= scale;
        c->box[axis + 2] *= scale;
      }
    }
  }
  return 1;
}

static int command_clip(GpuBuilder *b, const AppPaint *p) {
  if (p->clipped && !clip(b, p->clip.x, p->clip.y, p->clip.w, p->clip.h, 0, 0)) {
    return 0;
  }
  const AppShape *s = &p->shape;
  if (p->shape_count && s->kind == APP_SHAPE_CORNERS) {
    return corner_clips(b, s);
  }
  return !p->shape_count || clip(b, s->x, s->y, s->w, s->h, s->radius,
                                 s->kind == APP_SHAPE_CIRCLE ? 2 : 1);
}

static void raster_lock(void) {
  while (__atomic_test_and_set(&rasters.lock, __ATOMIC_ACQUIRE)) {
  }
}

static void raster_unlock(void) {
  __atomic_clear(&rasters.lock, __ATOMIC_RELEASE);
}

static int raster_key_equal(const RasterKey *a, const RasterKey *b) {
  if (a->kind != b->kind || a->w != b->w || a->h != b->h || a->radius != b->radius ||
      a->pw != b->pw || a->ph != b->ph ||
      memcmp(&a->scale, &b->scale, sizeof a->scale) ||
      memcmp(&a->tile, &b->tile, sizeof a->tile)) {
    return 0;
  }
  if (a->kind == RasterShadow) {
    return !memcmp(&a->shadow, &b->shadow, sizeof a->shadow) &&
           !memcmp(&a->box, &b->box, sizeof a->box);
  }
  if (a->kind == RasterBox &&
      (a->color != b->color || a->gradient_set != b->gradient_set ||
       memcmp(&a->paint, &b->paint, sizeof a->paint))) {
    return 0;
  }
  if (a->kind == RasterGradient || a->gradient_set) {
    return !memcmp(&a->gradient, &b->gradient, sizeof a->gradient);
  }
  return 1;
}

static GpuImage *raster_find(const RasterKey *key) {
  GpuImage *image = NULL;
  raster_lock();
  for (size_t i = 0; i < rasters.count && !image; i++) {
    Raster *r = &rasters.entries[i];
    if (raster_key_equal(&r->key, key)) {
      r->used = ++rasters.clock;
      image = r->image;
      gpu_image_retain(image);
    }
  }
  raster_unlock();
  return image;
}

static void raster_store(const RasterKey *key, GpuImage *image) {
  size_t bytes = (size_t)image->width * image->height * (image->mask ? 1 : 4);
  if (bytes > RASTER_BYTES) {
    return;
  }
  raster_lock();
  while (rasters.count &&
         (rasters.count == RASTER_ENTRIES || rasters.bytes + bytes > RASTER_BYTES)) {
    size_t oldest = 0;
    for (size_t i = 1; i < rasters.count; i++) {
      if (rasters.entries[i].used < rasters.entries[oldest].used) {
        oldest = i;
      }
    }
    rasters.bytes -= rasters.entries[oldest].bytes;
    gpu_image_release(rasters.entries[oldest].image);
    rasters.entries[oldest] = rasters.entries[--rasters.count];
  }
  if (grow((void **)&rasters.entries, &rasters.capacity, rasters.count + 1,
           sizeof(Raster))) {
    gpu_image_retain(image);
    Raster *dst = &rasters.entries[rasters.count++];
    memset(&dst->key, 0, sizeof dst->key);
    dst->key.kind = key->kind;
    dst->key.w = key->w;
    dst->key.h = key->h;
    dst->key.pw = key->pw;
    dst->key.ph = key->ph;
    dst->key.radius = key->radius;
    dst->key.tile = key->tile;
    dst->key.scale = key->scale;
    if (key->kind == RasterShadow) {
      dst->key.shadow = key->shadow;
      dst->key.box = key->box;
    } else if (key->kind == RasterBox) {
      dst->key.color = key->color;
      dst->key.paint = key->paint;
      dst->key.gradient_set = key->gradient_set;
    }
    if (key->kind == RasterGradient || (key->kind == RasterBox && key->gradient_set)) {
      dst->key.gradient = key->gradient;
    }
    dst->image = image;
    dst->bytes = bytes;
    dst->used = ++rasters.clock;
    rasters.bytes += bytes;
  }
  raster_unlock();
}

static int raster_dimensions(const AppRect *r, float scale, int *w, int *h) {
  double width = round((double)r->w * scale);
  double height = round((double)r->h * scale);
  if (!(width > 0 && height > 0 && width <= INT_MAX && height <= INT_MAX)) {
    return 0;
  }
  *w = (int)width;
  *h = (int)height;
  return 1;
}

static unsigned char *bytes_from_words(uint32_t *words, size_t count) {
  unsigned char *bytes = (unsigned char *)words;
  for (size_t i = 0; i < count; i++) {
    uint32_t p = words[i];
    bytes[i * 4] = (unsigned char)(p >> 16);
    bytes[i * 4 + 1] = (unsigned char)(p >> 8);
    bytes[i * 4 + 2] = (unsigned char)p;
    bytes[i * 4 + 3] = (unsigned char)(p >> 24);
  }
  return bytes;
}

/* A full-width vertical wash has one distinct column. Keep the original
 * CSS geometry for sampling and stretch only the texture on the GPU. */
static int gradient_column(const CssGradient *g, const CssBorderPaint *box) {
  if (g->kind || g->direction_x || (!g->direction_y && fmod(g->angle, 180) != 0)) {
    return 0;
  }
  if (!box) {
    return 1;
  }
  if (box->inset.count || box->background.repeat[0] != 0) {
    return 0;
  }
  for (int i = 0; i < 4; i++) {
    if (box->width[i] || box->radius[2 * i] || box->radius[2 * i + 1] ||
        box->background.clip[i]) {
      return 0;
    }
  }
  return 1;
}

static GpuImage *box_raster(const RasterKey *key) {
  int w = key->pw, h = key->ph;
  AppRect local = {
      .w = key->w, .h = key->h, .color = key->color, .css_box = key->paint};
  if (!(w > 0 && h > 0)) {
    return NULL;
  }
  CssGradient gradient = key->gradient;
  css_border_scale(&local.css_box, &gradient, key->scale);
  local.w = w;
  local.h = h;
  if (key->tile.w) {
    w = key->tile.w;
    h = key->tile.h;
  } else if (w > 16384 || h > 16384 || (size_t)w * h > 16u * 1024 * 1024) {
    return NULL;
  }
  local.background_gradient = key->gradient_set ? &gradient : NULL;
  if (key->gradient_set && !key->tile.w && gradient_column(&gradient, &local.css_box)) {
    w = 1;
  }
  uint32_t *words = malloc((size_t)w * h * 4);
  for (int y = 0; words && y < h; y += RASTER_TILE) {
    for (int x = 0; words && x < w; x += RASTER_TILE) {
      unsigned tw = w - x < RASTER_TILE ? w - x : RASTER_TILE;
      unsigned th = h - y < RASTER_TILE ? h - y : RASTER_TILE;
      if (!css_border_raster(&local, key->tile.x + x, key->tile.y + y, tw, th,
                             words + (size_t)y * w + x, w, 1)) {
        free(words);
        words = NULL;
      }
    }
  }
  return words ? image_wrap(bytes_from_words(words, (size_t)w * h), w, h, 0) : NULL;
}

static GpuImage *gradient_raster(const RasterKey *key) {
  int w = key->pw, h = key->ph;
  CssGradientPaint paint;
  if (!(w > 0 && h > 0 && w <= 16384 && h <= 16384 &&
        (size_t)w * h <= 16u * 1024 * 1024) ||
      !css_gradient_prepare(&key->gradient, key->w, key->h, &paint)) {
    return NULL;
  }
  if (gradient_column(&key->gradient, NULL)) {
    w = 1;
  }
  double sx = (double)key->w / w, sy = (double)key->h / h;
  uint32_t *words = malloc((size_t)w * h * 4);
  for (int y = 0; words && y < h; y++) {
    for (int x = 0; x < w; x++) {
      uint32_t c = css_gradient_sample(&paint, (x + .5) * sx, (y + .5) * sy);
      unsigned a = c >> 24;
      words[(size_t)y * w + x] =
          (a << 24) | ((((c >> 16) & 255) * a + 127) / 255 << 16) |
          ((((c >> 8) & 255) * a + 127) / 255 << 8) | (((c & 255) * a + 127) / 255);
    }
  }
  return words ? image_wrap(bytes_from_words(words, (size_t)w * h), w, h, 0) : NULL;
}

static GpuImage *shadow_raster(const UiMaskBox *box, const BoxShadow *shadow,
                               float scale, const UiShadowFrame *frame) {
  RasterKey key = {0};
  key.kind = RasterShadow;
  key.scale = scale;
  key.pw = frame->w;
  key.ph = frame->h;
  key.box = *box;
  key.box.w = key.box.h = 0;
  key.shadow = *shadow;
  key.shadow.color = 0;
  GpuImage *image = raster_find(&key);
  if (!image) {
    image = image_wrap(ui_shadow_pixels(box, shadow, scale), frame->w, frame->h, 1);
    if (image) {
      raster_store(&key, image);
    }
  }
  return image;
}

static GpuImage *raster(int kind, const AppRect *r, float scale, const AppClip *tile,
                        int pw, int ph) {
  RasterKey key = {0};
  key.kind = kind;
  key.w = r->w;
  key.h = r->h;
  key.pw = pw;
  key.ph = ph;
  key.radius = r->radius;
  key.scale = scale;
  if (tile) {
    key.tile = *tile;
  }
  key.gradient_set = 0;
  if (kind == RasterBox) {
    key.color = r->color;
    memcpy(&key.paint, &r->css_box, sizeof key.paint);
  }
  if (r->background_gradient) {
    key.gradient_set = 1;
    memcpy(&key.gradient, r->background_gradient, sizeof key.gradient);
  }
  GpuImage *image = raster_find(&key);
  if (!image) {
    image = kind == RasterBox ? box_raster(&key) : gradient_raster(&key);
    if (image) {
      raster_store(&key, image);
    }
  }
  return image;
}

static int box_tiles(GpuBuilder *b, const AppRect *r, const float *at, float scale,
                     int w, int h) {
  // Keep the full CSS geometry, but allocate only tiles visible through the
  // current transform. One-pixel gutters preserve filtering across tile edges.
  double left = INFINITY, top = INFINITY, right = -INFINITY, bottom = -INFINITY;
  for (int i = 0; i < 4; i++) {
    double x, y;
    if (!app_transform_inverse_point(b->state.matrix, i & 1 ? b->scene->width : 0,
                                     i & 2 ? b->scene->height : 0, &x, &y)) {
      return 1;
    }
    x = (x - at[0]) * w / at[2];
    y = (y - at[1]) * h / at[3];
    left = fmin(left, x);
    top = fmin(top, y);
    right = fmax(right, x);
    bottom = fmax(bottom, y);
  }
  int x0 = (int)fmax(0, fmin(w, floor(left / RASTER_TILE) * RASTER_TILE));
  int y0 = (int)fmax(0, fmin(h, floor(top / RASTER_TILE) * RASTER_TILE));
  int x1 = (int)fmax(0, fmin(w, ceil(right)));
  int y1 = (int)fmax(0, fmin(h, ceil(bottom)));
  /* Only the edges of the box are smoothed. Between tiles, the page would show. */
  int ok = 1;
  b->whole = at;
  for (int y = y0; ok && y < y1;) {
    int th = h - y < RASTER_TILE ? h - y : RASTER_TILE;
    for (int x = x0; ok && x < x1;) {
      int tw = w - x < RASTER_TILE ? w - x : RASTER_TILE;
      AppClip tile = {.x = x > 0 ? x - 1 : 0, .y = y > 0 ? y - 1 : 0};
      tile.w = tw + (x > 0) + (w - x > tw);
      tile.h = th + (y > 0) + (h - y > th);
      GpuImage *image = raster(RasterBox, r, scale, &tile, w, h);
      if (!image) {
        b->whole = NULL;
        return fail(b, "CSS box tile raster failed");
      }
      ok = gpu_builder_image(b, image, at[0] + x * at[2] / w, at[1] + y * at[3] / h,
                             tw * at[2] / w, th * at[3] / h, 0, 0xffffffff,
                             (float)(x - tile.x) / tile.w, (float)(y - tile.y) / tile.h,
                             (float)(x - tile.x + tw) / tile.w,
                             (float)(y - tile.y + th) / tile.h);
      gpu_image_release(image);
      x += tw;
    }
    y += th;
  }
  b->whole = NULL;
  return ok;
}

/* Where a box lands on the display, moved to whole pixels when the transform only
 * shifts, as browsers place boxes. A box laid out in CSS pixels starts between two
 * display pixels at most scales (403 at 125 % is 503.75); drawn there, every edge
 * and border line smears over two rows. Each edge rounds on its own, so boxes that
 * touch keep touching. AT gets the place in layout units, PW and PH its pixels;
 * PW stays 0 when the box can't be moved. */
static void snap_box(const GpuBuilder *b, float x, float y, float w, float h,
                     float at[4], int *pw, int *ph) {
  at[0] = x;
  at[1] = y;
  at[2] = w;
  at[3] = h;
  *pw = *ph = 0;
  float s = b->scene->capture.scale;
  const float *m = b->state.matrix;
  if (!shifts_only(b) || !(s > 0) || !isfinite(m[4]) || !isfinite(m[5])) {
    return;
  }
  double x0 = round((x + m[4]) * (double)s), x1 = round((x + w + m[4]) * (double)s);
  double y0 = round((y + m[5]) * (double)s), y1 = round((y + h + m[5]) * (double)s);
  if (!(x1 > x0 && y1 > y0 && x1 - x0 <= INT_MAX && y1 - y0 <= INT_MAX)) {
    return; /* thinner than a pixel: keep its coverage */
  }
  at[0] = (float)(x0 / s - m[4]);
  at[1] = (float)(y0 / s - m[5]);
  at[2] = (float)((x1 - x0) / s);
  at[3] = (float)((y1 - y0) / s);
  *pw = (int)(x1 - x0);
  *ph = (int)(y1 - y0);
}

void gpu_builder_snap(const GpuBuilder *b, float box[4], int *width, int *height) {
  snap_box(b, box[0], box[1], box[2], box[3], box, width, height);
  if (!*width) {
    float scale = b->scene->capture.scale;
    *width = (int)ceilf(box[2] * scale);
    *height = (int)ceilf(box[3] * scale);
    box[2] = *width / scale;
    box[3] = *height / scale;
  }
}

int gpu_builder_line(GpuBuilder *b, float x, float y, float w, float h,
                     unsigned long color) {
  float scale = b->scene->capture.scale;
  gpu_builder_align(b, &x, &y);
  w = fmaxf(1, roundf(w * scale)) / scale;
  h = fmaxf(1, roundf(h * scale)) / scale;
  return gpu_builder_rect(b, x, y, w, h, 0, 0, color, 0);
}

int gpu_text_visible(const GpuImage *mask, const AppText *text, float scale, float x,
                     float y, float part[4]) {
  part[0] = part[1] = 0;
  part[2] = (float)mask->width;
  part[3] = (float)mask->height;
  if (text->clip_w > 0) {
    part[0] = fmaxf(0, roundf((text->clip_x - x) * scale));
    part[1] = fmaxf(0, roundf((text->clip_y - y) * scale));
    part[2] = fminf(part[2], roundf((text->clip_x + text->clip_w - x) * scale));
    part[3] = fminf(part[3], roundf((text->clip_y + text->clip_h - y) * scale));
  }
  return part[2] > part[0] && part[3] > part[1];
}

/* An outline goes around the box where that landed on the display. Its line and its
 * distance are whole pixels, as in browsers: 3px at 125 % are 3 pixels, not 3.75. */
static void snap_outline(const GpuBuilder *b, const AppRect *r, float at[4], int *pw,
                         int *ph) {
  int pad = r->outline + r->outline_offset;
  float s = b->scene->capture.scale;
  snap_box(b, r->x + pad, r->y + pad, r->w - 2 * pad, r->h - 2 * pad, at, pw, ph);
  int line = (int)(r->outline * s + .001f);
  int grow = (line < 1 ? 1 : line) + (int)(r->outline_offset * s);
  if (*pw + 2 * grow <= 0 || *ph + 2 * grow <= 0 || !*pw) {
    snap_box(b, r->x, r->y, r->w, r->h, at, pw, ph);
    return;
  }
  *pw += 2 * grow;
  *ph += 2 * grow;
  at[0] -= grow / s;
  at[1] -= grow / s;
  at[2] = *pw / s;
  at[3] = *ph / s;
}

/* A line of the shader's ring in whole display pixels, at least one. */
static float snap_line(const GpuBuilder *b, float line) {
  float s = b->scene->capture.scale;
  if (!(line > 0) || !shifts_only(b) || !(s > 0)) {
    return line;
  }
  return fmaxf(1, floorf(line * s + .001f)) / s;
}

/* AT, PW and PH come from snap_box. */
/* Draws the pixels from X0, Y0 to X1, Y1 of a shadow that starts at AT. The middle
 * column and row of its picture stretch. */
static int shadow_part(GpuBuilder *b, GpuImage *image, const UiShadowFrame *f,
                       const float *at, uint32_t tint, int x0, int y0, int x1, int y1) {
  if (x1 <= x0 || y1 <= y0) {
    return 1;
  }
  const int from[2] = {x0, y0}, to[2] = {x1, y1}, size[2] = {f->w, f->h};
  const int more[2] = {f->across, f->down};
  float uv[4], scale = b->scene->capture.scale;
  for (int i = 0; i < 2; i++) {
    const int middle = size[i] / 2, after = from[i] > middle ? more[i] : 0;
    const int stretched = more[i] && from[i] == middle;
    uv[i] = (stretched ? (float)middle + .5f : (float)(from[i] - after)) / size[i];
    uv[i + 2] = stretched ? uv[i] : (float)(to[i] - after) / size[i];
  }
  /* Neighbors get the very same edge, or a turned shadow has cracks. */
  const float x = at[0] + x0 / scale, y = at[1] + y0 / scale;
  return gpu_builder_image(b, image, x, y, at[0] + x1 / scale - x,
                           at[1] + y1 / scale - y, 0, tint, uv[0], uv[1], uv[2], uv[3]);
}

static int shadow_draw(GpuBuilder *b, const AppRect *r, const BoxShadow *s,
                       const float *box, uint32_t tint) {
  const float scale = b->scene->capture.scale;
  const UiMaskBox key = ui_mask_box(r);
  const UiShadowFrame f = ui_shadow_frame(&key, s, scale);
  GpuImage *image = shadow_raster(&key, s, scale, &f);
  if (!image) {
    return fail(b, "shadow raster failed");
  }
  const int w = f.w + f.across, h = f.h + f.down;
  float at[2] = {box[0] + s->x - (w / scale - box[2]) / 2,
                 box[1] + s->y - (h / scale - box[3]) / 2};
  /* Its pixels on the display's own, rather than resampled between two. */
  const float *m = b->state.matrix;
  for (int i = 0; i < 2 && shifts_only(b); i++) {
    if (isfinite(m[4 + i])) {
      at[i] = roundf((at[i] + m[4 + i]) * scale) / scale - m[4 + i];
    }
  }
  /* Nothing of it shows in the box. Between the corners, leave that out. The box can
   * lie a pixel off, and its edge can let through what is behind it. A turned shadow
   * needs parts that share whole edges. */
  const int cut = shifts_only(b) && !b->moving;
  const int hole[4] = {f.box[0] + 3, f.box[1] + 3, f.box[2] - 3, f.box[3] - 3};
  const int columns = f.across ? 3 : 1, rows = f.down ? 3 : 1;
  const int xs[4] = {0, columns > 1 ? f.w / 2 : w, f.w / 2 + 1 + f.across, w};
  const int ys[4] = {0, rows > 1 ? f.h / 2 : h, f.h / 2 + 1 + f.down, h};
  const float whole[4] = {at[0], at[1], w / scale, h / scale};
  int ok = 1;
  b->whole = whole;
  for (int i = 0; ok && i < rows * columns; i++) {
    const int column = i % columns, row = i / columns;
    const int x0 = xs[column], y0 = ys[row], x1 = xs[column + 1], y1 = ys[row + 1];
    if (cut && column == 1 && y0 < hole[3] && y1 > hole[1] && hole[1] < hole[3]) {
      ok = shadow_part(b, image, &f, at, tint, x0, y0, x1,
                       hole[1] < y1 ? hole[1] : y1) &&
           shadow_part(b, image, &f, at, tint, x0, hole[3] > y0 ? hole[3] : y0, x1, y1);
    } else if (cut && row == 1 && x0 < hole[2] && x1 > hole[0] && hole[0] < hole[2]) {
      ok = shadow_part(b, image, &f, at, tint, x0, y0, hole[0] < x1 ? hole[0] : x1,
                       y1) &&
           shadow_part(b, image, &f, at, tint, hole[2] > x0 ? hole[2] : x0, y0, x1, y1);
    } else {
      ok = shadow_part(b, image, &f, at, tint, x0, y0, x1, y1);
    }
  }
  b->whole = NULL;
  gpu_image_release(image);
  return ok;
}

static int raster_draw(GpuBuilder *b, int kind, const AppRect *r, const float *at,
                       int pw, int ph, float radius, uint32_t tint) {
  float scale = b->scene->capture.scale;
  int width = pw, height = ph;
  if (!(width > 0 && height > 0) && !raster_dimensions(r, scale, &width, &height)) {
    width = height = 0;
  }
  // A box larger than the view is drawn from the tiles that can be seen. A whole
  // picture of it may be too large to keep, and would be drawn again every time.
  if (kind == RasterBox && width > 0 &&
      ((double)r->w * r->h > (double)b->scene->width * b->scene->height ||
       width > 16384 || height > 16384 || (size_t)width * height > 16u * 1024 * 1024)) {
    return box_tiles(b, r, at, scale, width, height);
  }
  GpuImage *image = raster(kind, r, scale, NULL, width, height);
  if (!image) {
    return fail(b, "CSS box raster failed");
  }
  int ok =
      gpu_builder_image(b, image, at[0], at[1], at[2], at[3], radius, tint, 0, 0, 1, 1);
  gpu_image_release(image);
  return ok;
}

/* An opaque solid border matching the fill adds no visible edge. Draw the
 * outer shape once, just as for a zero-width border. Translucent layers
 * must still composite separately even when both colors match. */
static int plain_round_box(const AppRect *r, float *radius) {
  const CssBorderPaint *paint = &r->css_box;
  if (r->background_gradient || paint->inset.count) {
    return 0;
  }
  for (int i = 0; i < 8; i++) {
    if (paint->radius[i] != paint->radius[0]) {
      return 0;
    }
  }
  for (int i = 0; i < 4; i++) {
    if (paint->shape[i] != 1 || paint->background.clip[i] != 0) {
      return 0;
    }
    if (paint->width[i] != 0 && (paint->style[i] != CSS_BORDER_SOLID ||
                                 style_background_alpha(r->color) != 255 ||
                                 paint->color[i] != style_argb(r->color))) {
      return 0;
    }
  }
  *radius = paint->radius[0];
  return 1;
}

static int box(GpuBuilder *b, const AppRect *r) {
  float at[4];
  int pw, ph;
  if (r->outline) {
    snap_outline(b, r, at, &pw, &ph);
  } else {
    snap_box(b, r->x, r->y, r->w, r->h, at, &pw, &ph);
  }
  for (int i = r->shadows.count - 1; i >= 0; i--) {
    const BoxShadow *s = &r->shadows.layers[i];
    uint32_t c = (uint32_t)(s->color << 8) | (s->color >> 24);
    if (!shadow_draw(b, r, s, at, c)) {
      return 0;
    }
  }
  if (r->w <= 0 || r->h <= 0) {
    return 1;
  }
  if (r->appearance.kind) {
    return b->scene->capture.box ? b->scene->capture.box(b->scene->capture.user, b, r)
                                 : fail(b, "native appearance provider unavailable");
  }
  if (r->css_box.active) {
    float radius;
    if (plain_round_box(r, &radius)) {
      return gpu_builder_round_fill(b, at[0], at[1], at[2], at[3], radius, r->color);
    }
    return raster_draw(b, RasterBox, r, at, pw, ph, 0, 0xffffffff);
  }
  float line = snap_line(b, r->border);
  if (!r->background_gradient) {
    return gpu_builder_rect(b, at[0], at[1], at[2], at[3], r->radius, line, r->color,
                            r->border_color);
  }
  return gpu_builder_rect(b, at[0], at[1], at[2], at[3], r->radius, 0, r->color, 0) &&
         raster_draw(b, RasterGradient, r, at, pw, ph, r->radius, 0xffffffff) &&
         gpu_builder_rect(b, at[0], at[1], at[2], at[3], r->radius, line,
                          STYLE_TRANSPARENT, r->border_color);
}

static int group_begin(GpuBuilder *b, int opacity, const AppEffect *effect) {
  if (b->group_count == GPU_MAX_GROUPS) {
    return fail(b, "opacity nesting exceeded");
  }
  GpuBatch *g = batch(b, GPU_GROUP_BEGIN, -1);
  if (!g) {
    return 0;
  }
  g->effect = effect;
  g->sigma = g->shift[0] = g->shift[1] = 0;
  if (effect && (effect->kind == EFFECT_BLUR || effect->kind == EFFECT_SHADOW)) {
    const float *m = b->state.matrix, *way = effect->value;
    g->sigma = effect_reach(effect) / 3 * sqrtf(fabsf(m[0] * m[3] - m[1] * m[2]));
    if (effect->kind == EFFECT_SHADOW) {
      g->shift[0] = m[0] * way[0] + m[2] * way[1];
      g->shift[1] = m[1] * way[0] + m[3] * way[1];
    }
    /* A pixel depends on those around it. */
    b->scene->stretched = 1;
  }
  int top = b->group_count++;
  b->groups[top] = (int)(g - b->scene->batches);
  b->alpha[top] = fmaxf(0, fminf(1, opacity / 65535.f));
  b->bounds[top][0] = b->bounds[top][1] = INFINITY;
  b->bounds[top][2] = b->bounds[top][3] = -INFINITY;
  return 1;
}

/* The pixels a group covers, from the BOUNDS of what it holds. OPEN begins it. */
static void group_area(const GpuScene *s, const GpuBatch *open, const float *held,
                       float *out) {
  float span[2], bounds[4], reach = 3 * open->sigma;
  gpu_scene_span(s, span);
  for (int i = 0; i < 2; i++) {
    bounds[i] = fminf(held[i], held[i] + open->shift[i] - reach);
    bounds[i + 2] = fmaxf(held[i + 2], held[i + 2] + open->shift[i] + reach);
  }
  out[0] = fmaxf(0, floorf(bounds[0]) - 1);
  out[1] = fmaxf(0, floorf(bounds[1]) - 1);
  out[2] = fminf(span[0], ceilf(bounds[2]) + 1);
  out[3] = fminf(span[1], ceilf(bounds[3]) + 1);
  if (!(out[2] > out[0] && out[3] > out[1])) {
    memset(out, 0, 4 * sizeof *out);
  }
}

static void group_uv(float *uv, const float *area, const float *span) {
  uv[0] = area[0] / span[0];
  uv[1] = 1 - area[1] / span[1];
  uv[2] = area[2] / span[0];
  uv[3] = 1 - area[3] / span[1];
}

/* Keep the opening clip across growth of either array at the closing batch. */
static int close_group(GpuBuilder *b, int open) {
  GpuScene *s = b->scene;
  int count = s->batches[open].clip_count;
  GpuClip clips[GPU_MAX_CLIPS];
  if (count) {
    memcpy(clips, s->batches[open].clips, (size_t)count * sizeof *clips);
  }
  if (!batch_with_clips(b, GPU_GROUP_END, -1, clips, count)) {
    return 0;
  }
  GpuBatch *end = &s->batches[s->batch_count - 1];
  end->effect = s->batches[open].effect;
  end->sigma = s->batches[open].sigma;
  memcpy(end->shift, s->batches[open].shift, sizeof end->shift);
  s->batches[open].end = (int)s->batch_count - 1;
  return 1;
}

static int group_end(GpuBuilder *b) {
  if (!b->group_count) {
    return fail(b, "unbalanced opacity end");
  }
  GpuScene *s = b->scene;
  int top = --b->group_count;
  GpuBatch *begin = &s->batches[b->groups[top]];
  float span[2];
  gpu_scene_span(s, span);
  group_area(s, begin, b->bounds[top], begin->bounds);
  float x0 = begin->bounds[0], y0 = begin->bounds[1], x1 = begin->bounds[2],
        y1 = begin->bounds[3];
  float uv[4];
  group_uv(uv, begin->bounds, span);
  if (!close_group(b, b->groups[top])) {
    return 0;
  }
  /* An empty group may still move into view. */
  if (x1 <= x0 && !s->motion_count) {
    return 1;
  }
  float a = b->alpha[top], c[4] = {a, a, a, a};
  if (!emit(b, identity, x0, y0, x1 - x0, y1 - y0, 0, 0, 1, c, uv)) {
    return 0;
  }
  s->batches[s->batch_count - 1].count = 6;
  return 1;
}

/* Android looks up every pixel. Over a strip this thin the difference is below a
 * hundredth of one. */
enum { STRETCH_STRIPS = 48 };

static int stretch_begin(GpuBuilder *b, const AppStretch *s) {
  if (!gpu_builder_push(b, NULL, &s->clip)) {
    return 0;
  }
  int ok = group_begin(b, 65535, NULL);
  gpu_builder_pop(b);
  return ok;
}

static int stretch_end(GpuBuilder *b, const AppStretch *stretch) {
  static const float white[4] = {1, 1, 1, 1};
  if (!b->group_count) {
    return fail(b, "unbalanced stretch end");
  }
  GpuScene *s = b->scene;
  int open = b->groups[--b->group_count];
  const AppClip *box = &stretch->box;
  float bounds[4] = {box->x, box->y, box->x + box->w, box->y + box->h};
  group_area(s, &s->batches[open], bounds, s->batches[open].bounds);
  if (!close_group(b, open)) {
    return 0;
  }
  int end = s->batches[open].end;
  s->batches[end].stretched = 1;
  s->stretched = 1;
  float span[2];
  gpu_scene_span(s, span);
  int down = stretch->down;
  float start = down ? box->y : box->x, size = down ? box->h : box->w, at = 0;
  for (int i = 1; i <= STRETCH_STRIPS; i++) {
    float to = size * i / STRETCH_STRIPS;
    float a = start + app_stretch_source(stretch->amount, at, size);
    float z = start + app_stretch_source(stretch->amount, to, size);
    float uv[4] = {
        (down ? bounds[0] : a) / span[0], 1 - (down ? a : bounds[1]) / span[1],
        (down ? bounds[2] : z) / span[0], 1 - (down ? z : bounds[3]) / span[1]};
    if (!emit(b, identity, down ? box->x : start + at, down ? start + at : box->y,
              down ? box->w : to - at, down ? to - at : box->h, 0, 0, 1, white, uv)) {
      return 0;
    }
    /* The strips are parts of one box: only its own edges are smoothed. */
    for (int k = 1; k <= 6; k++) {
      float *whole = s->vertices[s->vertex_count - k].box;
      whole[0] = box->x;
      whole[1] = box->y;
      whole[2] = box->w;
      whole[3] = box->h;
    }
    s->batches[end].count += 6;
    at = to;
  }
  return 1;
}

/* A box that a transform turns or that a motion carries keeps its sharp ends. */
static int fade_begin(GpuBuilder *b, const AppFade *f) {
  const float *m = b->state.matrix;
  if (!shifts_only(b) || m[4] != 0 || m[5] != 0 || b->moving || b->sliding ||
      b->group_count == GPU_MAX_GROUPS) {
    return 0;
  }
  if (!gpu_builder_push(b, NULL, &f->clip)) {
    return 0;
  }
  int ok = group_begin(b, 65535, NULL);
  gpu_builder_pop(b);
  return ok;
}

/* The rows from A to Z of a layer that fills BOX, at one strength. */
static int fade_part(GpuBuilder *b, const AppFade *f, int end, const float *span,
                     float a, float z, float strength) {
  const AppClip *box = &f->box;
  if (z <= a) {
    return 1;
  }
  float color[4] = {strength, strength, strength, strength};
  float at[4] = {f->down ? box->x : a, f->down ? a : box->y,
                 f->down ? box->x + box->w : z, f->down ? z : box->y + box->h};
  float uv[4];
  group_uv(uv, at, span);
  if (!emit(b, identity, at[0], at[1], at[2] - at[0], at[3] - at[1], 0, 0, 1, color,
            uv)) {
    return 0;
  }
  GpuScene *s = b->scene;
  for (int k = 1; k <= 6; k++) {
    float *whole = s->vertices[s->vertex_count - k].box;
    whole[0] = box->x;
    whole[1] = box->y;
    whole[2] = box->w;
    whole[3] = box->h;
  }
  s->batches[end].count += 6;
  return 1;
}

/* Each strip is so thin that its step in strength is not seen. */
static int fade_end(GpuBuilder *b, const AppFade *f) {
  enum { STRIPS = 64 };

  GpuScene *s = b->scene;
  int open = b->groups[--b->group_count];
  const AppClip *box = &f->box;
  float bounds[4] = {box->x, box->y, box->x + box->w, box->y + box->h}, span[2];
  group_area(s, &s->batches[open], bounds, s->batches[open].bounds);
  if (!close_group(b, open)) {
    return 0;
  }
  int end = s->batches[open].end;
  s->batches[end].stretched = 1;
  gpu_scene_span(s, span);
  float from = f->down ? box->y : box->x, to = from + (f->down ? box->h : box->w);
  float length[2] = {f->start > 1 ? f->start : 0, f->end > 1 ? f->end : 0};
  int ok = fade_part(b, f, end, span, from + length[0], to - length[1], 1);
  for (int side = 0; ok && side < 2; side++) {
    int count = (int)fminf(STRIPS, ceilf(length[side] * 2));
    for (int i = 0; ok && i < count; i++) {
      float near = length[side] * i / count, far = length[side] * (i + 1) / count;
      ok = side
               ? fade_part(b, f, end, span, to - far, to - near, (i + .5f) / count)
               : fade_part(b, f, end, span, from + near, from + far, (i + .5f) / count);
    }
  }
  return ok;
}

/* The inner of two lists that end at the same paint ends first. */
static int fades_end(GpuBuilder *b, const App *a, int at, unsigned *open) {
  for (;;) {
    int last = -1;
    for (int i = 0; i < a->nfade; i++) {
      if ((*open >> i & 1) && a->fade[i].to == at &&
          (last < 0 || a->fade[i].from >= a->fade[last].from)) {
        last = i;
      }
    }
    if (last < 0) {
      return 1;
    }
    *open &= ~(1u << last);
    if (!fade_end(b, &a->fade[last])) {
      return 0;
    }
  }
}

static int fades_begin(GpuBuilder *b, const App *a, int at, unsigned *open) {
  for (int i = 0; i < a->nfade; i++) {
    const AppFade *f = &a->fade[i];
    if (f->from == at && f->to > at) {
      *open |= (unsigned)fade_begin(b, f) << i;
    }
  }
  return !b->failed;
}

static int three(GpuBuilder *b, const AppImage *im) {
  static const float white[4] = {1, 1, 1, 1}, uv[4] = {0, 1, 1, 0};
  GpuScene *s = b->scene;
  if (!s->capture.retain_three || !s->capture.release_three) {
    return fail(b, "Three lifetime provider unavailable");
  }
  if (im->w <= 0 || im->h <= 0) {
    return 1;
  }
  if (!isfinite(im->scene_dpr) || im->scene_dpr < 0) {
    return fail(b, "invalid Three pixel ratio");
  }
  GpuBatch *g = batch(b, GPU_THREE, -1);
  if (!g) {
    return 0;
  }
  g->width = im->w;
  g->height = im->h;
  g->three_dpr = im->scene_dpr;
  g->three_single_sample = im->scene_single_sample;
  g->three_multisample = im->scene_multisample;
  g->three = s->capture.retain_three(s->capture.user, im);
  if (!g->three) {
    return fail(b, "Three scene capture failed");
  }
  b->source = (uint64_t)(uintptr_t)g->three;
  if (g->three_dpr) {
    b->source ^= hash((const unsigned char *)&g->three_dpr, sizeof g->three_dpr);
  }
  if (!emit(b, b->state.matrix, im->x, im->y, im->w, im->h, im->radius, 0, 1, white,
            uv)) {
    return 0;
  }
  s->batches[s->batch_count - 1].count = 6;
  return 1;
}

static uint64_t hash(const unsigned char *p, size_t n) {
  uint64_t h = 0x9e3779b97f4a7c15ull ^ n, v;
  size_t i = 0;
  for (; i + 8 <= n; i += 8) {
    memcpy(&v, p + i, 8);
    v *= 0xff51afd7ed558ccdull;
    v ^= v >> 33;
    h = (h ^ v) * 0xc4ceb9fe1a85ec53ull;
    h ^= h >> 29;
  }
  v = 0;
  memcpy(&v, p + i, n - i);
  h = (h ^ v) * 0xff51afd7ed558ccdull;
  h ^= h >> 33;
  h *= 0xc4ceb9fe1a85ec53ull;
  return h ^ (h >> 33);
}

static uint64_t damage_key(const GpuVertex *x, uint64_t source, uint64_t clips,
                           int kind, int glyph_page) {
  uint64_t words[3] = {source, clips, (uint64_t)kind};
  unsigned char bytes[sizeof(GpuVertex) + 6 * sizeof(float) + sizeof words];
  size_t n = 0;
  memcpy(bytes, x, sizeof *x);
  n += sizeof *x;
  memcpy(bytes + n, x[1].position, 2 * sizeof(float));
  n += 2 * sizeof(float);
  memcpy(bytes + n, x[2].position, 2 * sizeof(float));
  n += 2 * sizeof(float);
  if (glyph_page) {
    memset(bytes + offsetof(GpuVertex, uv), 0, sizeof x->uv);
  } else {
    memcpy(bytes + n, x[5].uv, 2 * sizeof(float));
    n += 2 * sizeof(float);
  }
  memcpy(bytes + n, words, sizeof words);
  n += sizeof words;
  return hash(bytes, n);
}

static void finish(GpuScene *s) {
  float span[2];
  gpu_scene_span(s, span);
  for (size_t i = 0; i < s->batch_count; i++) {
    GpuBatch *g = &s->batches[i];
    /* Stationary controls retain their damage keys during a scroll. During
     * a thumb fade the entire list can keep its keys and extents as well. */
    if (!g->dirty) {
      continue;
    }
    g->dirty = 0;
    if (g->count) {
      memcpy(g->extent, s->quads[g->first / 6].bounds, sizeof g->extent);
    } else {
      g->extent[0] = g->extent[1] = INFINITY;
      g->extent[2] = g->extent[3] = -INFINITY;
    }
    uint64_t clips = 0;
    int need_clips = g->clip_count;
    const GpuTexture *t = g->texture >= 0 ? &s->textures[g->texture] : NULL;
    uint64_t texture = t ? (t->id ? t->id : t->hash) : 0;
    if (g->effect) {
      texture = hash((const unsigned char *)g->effect, sizeof *g->effect);
    }
    g->translated_fill = g->kind == GPU_DRAW;
    g->simple = g->kind == GPU_DRAW || g->kind == GPU_GROUP_END;
    for (int v = g->first; v < g->first + g->count; v += 6) {
      GpuQuad *q = &s->quads[v / 6];
      const GpuVertex *x = &s->vertices[v];
      if (v != g->first) {
        include_bounds(g->extent, q->bounds);
      }
      /* Damage compares only quads intersecting the scene. Keep geometry
       * for later motion, which marks the batch dirty before a row enters. */
      if (q->bounds[3] <= 0 || q->bounds[1] >= span[1] || q->bounds[2] <= 0 ||
          q->bounds[0] >= span[0]) {
        q->key = 0;
      } else {
        if (need_clips) {
          clips =
              hash((const unsigned char *)g->clips, g->clip_count * sizeof(GpuClip));
          need_clips = 0;
        }
        q->key = damage_key(x, q->source || (t && t->glyph_page) ? q->source : texture,
                            clips, g->kind, t && t->glyph_page);
      }
      g->translated_fill &=
          x->params[1] == 0 && x->params[2] <= 1 && x->params[3] == 0 &&
          x[0].position[1] == x[1].position[1] &&
          x[0].position[0] == x[2].position[0] &&
          x[1].position[0] - x[0].position[0] == x[1].local[0] - x[0].local[0] &&
          x[2].position[1] - x[0].position[1] == x[2].local[1] - x[0].local[1];
      g->simple &= x->params[0] == 0 && x->params[1] == 0 &&
                   x[0].position[1] == x[1].position[1] &&
                   x[0].position[0] == x[2].position[0];
    }
  }
}

static void pool_lock(void) {
  while (__atomic_test_and_set(&scene_pool.lock, __ATOMIC_ACQUIRE)) {
  }
}

static void pool_unlock(void) {
  __atomic_clear(&scene_pool.lock, __ATOMIC_RELEASE);
}

static GpuScene *scene_acquire(void) {
  GpuScene *s = NULL;
  pool_lock();
  if (scene_pool.count) {
    s = scene_pool.entries[--scene_pool.count];
  }
  pool_unlock();
  return s ? s : calloc(1, sizeof *s);
}

static void scene_free(GpuScene *s) {
  free(s->vertices);
  free(s->quads);
  free(s->batches);
  free(s->clips);
  free(s->textures);
  free(s->placed);
  free(s->glyph_keys);
  free(s->motions);
  free(s->fades);
  free(s->poses);
  free(s);
}

void gpu_scene_destroy(GpuScene *s) {
  if (!s) {
    return;
  }
  for (size_t i = 0; i < s->batch_count; i++) {
    if (s->batches[i].three) {
      s->capture.release_three(s->capture.user, s->batches[i].three);
    }
  }
  for (size_t i = 0; i < s->texture_count; i++) {
    free(s->textures[i].pixels);
    gpu_image_release(s->textures[i].image);
  }
  s->id = s->capture_id = s->fade_base = 0;
  s->vertex_count = 0;
  s->batch_count = 0;
  s->clip_count = 0;
  s->texture_count = 0;
  s->motion_count = 0;
  s->follow = (AppFollow){0};
  s->glide_list = 0;
  s->fade_count = 0;
  s->stretched = 0;
  s->pose_count = 0;
  memset(&s->capture, 0, sizeof s->capture);
  if (s->vertex_capacity > SCENE_POOL_VERTICES) {
    free(s->vertices);
    s->vertices = NULL;
    s->vertex_capacity = 0;
  }
  if (s->quad_capacity > SCENE_POOL_VERTICES / 6) {
    free(s->quads);
    s->quads = NULL;
    s->quad_capacity = 0;
  }
  if (s->batch_capacity > SCENE_POOL_BATCHES) {
    free(s->batches);
    s->batches = NULL;
    s->batch_capacity = 0;
  }
  if (s->clip_capacity > SCENE_POOL_BATCHES * 2) {
    free(s->clips);
    s->clips = NULL;
    s->clip_capacity = 0;
  }
  if (s->texture_capacity > SCENE_POOL_TEXTURES) {
    free(s->textures);
    s->textures = NULL;
    s->texture_capacity = 0;
  }
  if (s->placed_capacity > SCENE_POOL_PLACED) {
    free(s->placed);
    s->placed = NULL;
    s->placed_capacity = 0;
  }
  if (s->glyph_keys_capacity > SCENE_POOL_PLACED) {
    free(s->glyph_keys);
    s->glyph_keys = NULL;
    s->glyph_keys_capacity = 0;
  }
  int pooled = 0;
  pool_lock();
  if (scene_pool.count < SCENE_POOL) {
    scene_pool.entries[scene_pool.count++] = s;
    pooled = 1;
  }
  pool_unlock();
  if (!pooled) {
    scene_free(s);
  }
}

int gpu_scene_width(const GpuScene *s) {
  return s ? s->width : 0;
}

int gpu_scene_height(const GpuScene *s) {
  return s ? s->height : 0;
}

size_t gpu_scene_vertex_count(const GpuScene *s) {
  return s ? s->vertex_count : 0;
}

size_t gpu_scene_batch_count(const GpuScene *s) {
  return s ? s->batch_count : 0;
}

/* From here on the commands follow the stored poses through the coordinates OUTER. */
static int motion_range(GpuBuilder *b, int pose, int count, uint64_t owners,
                        const float *outer, int fades) {
  GpuScene *s = b->scene;
  if (!grow((void **)&s->motions, &s->motion_capacity, s->motion_count + 1,
            sizeof *s->motions)) {
    fail(b, "motion allocation failed");
    return -1;
  }
  GpuMotion *m = &s->motions[s->motion_count];
  *m = (GpuMotion){.first = (int)s->batch_count,
                   .clips = b->state.clip_count,
                   .fade = fades ? (int)s->batch_count : -1,
                   .pose = pose,
                   .count = count,
                   .owners = owners,
                   .now = s->poses[pose]};
  memcpy(m->outer, outer, sizeof m->outer);
  b->split = 1;
  return (int)s->motion_count++;
}

static int motion_add(GpuBuilder *b, const AppPose *poses, int count, uint64_t owners,
                      const float *outer, int fades) {
  GpuScene *s = b->scene;
  if (!grow((void **)&s->poses, &s->pose_capacity, s->pose_count + count,
            sizeof *s->poses)) {
    fail(b, "motion allocation failed");
    return -1;
  }
  int pose = (int)s->pose_count;
  memcpy(s->poses + pose, poses, count * sizeof *s->poses);
  s->pose_count += count;
  return motion_range(b, pose, count, owners, outer, fades);
}

/* Follow the group that OPEN begins, if the scene says where it goes. OUTER are its
 * enclosing coordinates; NEXT is the command after OPEN. */
static int motion_begin(GpuBuilder *b, const App *a, const AppPaint *open,
                        const float *outer, const AppPaint *next) {
  GpuScene *s = b->scene;
  const AppMotion *motion = NULL;
  for (int i = 0; a->ahead && i < a->ahead->count && !motion; i++) {
    if (a->ahead->motion[i].index == open->index) {
      motion = &a->ahead->motion[i];
    }
  }
  if (!motion || !app_transform_determinant(open->transform) ||
      !app_transform_determinant(outer)) {
    return -1;
  }
  int fades = next->kind == PaintOpacityBegin;
  for (int i = 1; i < motion->count && !fades; i++) {
    if (motion->pose[i].opacity != motion->pose[0].opacity) {
      return -1;
    }
  }
  int at = motion_add(b, motion->pose, motion->count, motion->owners, outer, fades);
  if (at >= 0) {
    /* The scene is the authority for where the view is now. */
    GpuMotion *m = &s->motions[at];
    memcpy(m->now.transform, open->transform, sizeof m->now.transform);
    s->poses[m->pose] = m->now;
    b->moving++;
  }
  return at;
}

/* Contents that the renderer slides on, while they are open. */
typedef struct {
  const AppSlide *slide;
  int motion, depth, clip, clips;
  float reach[4]; /* what comes into sight: left, top, right and bottom */
} Slide;

static void slide_end(GpuBuilder *b, Slide *open) {
  b->scene->motions[open->motion].end = (int)b->scene->batch_count;
  b->split = 1;
  b->sliding = 0;
  b->slide = NULL;
  b->state.clip_count -= open->clips;
}

/* Allow a drag and the first part of a fast fling in either direction while
 * layout catches up. Shift the whole window at an end of the mounted rows.
 * The list, its thumb and paint culling must all use the same interval. */
static AppFollow slide_window(const AppSlide *slide) {
  AppFollow f = slide->follow;
  int64_t radius = 4LL * (f.down ? slide->port.h : slide->port.w);
  if ((int64_t)f.most - f.least > 2 * radius) {
    int64_t start = f.offset - radius;
    if (start < f.least) {
      start = f.least;
    } else if (start + 2 * radius > f.most) {
      start = f.most - 2 * radius;
    }
    f.least = (int)start;
    f.most = (int)(start + 2 * radius);
  }
  return f;
}

/* A list whose rows hold a fading one is drawn anew while it moves. */
static int holds_fade(const App *a, int from, int to) {
  for (int i = 0; i < a->nfade; i++) {
    if (a->fade[i].from > from && a->fade[i].to <= to) {
      return 1;
    }
  }
  return 0;
}

/* Slides start at paint AT. Those in others are left to the program. */
static int slide_begin(GpuBuilder *b, const App *a, int at, int depth, Slide *open) {
  for (int i = 0; a->ahead && i < a->ahead->slides && !open->slide; i++) {
    const AppSlide *s = &a->ahead->slide[i];
    if (s->from != at || s->from >= s->to || (s->count < 2 && !s->follow.gesture) ||
        (a->stretch.amount && a->stretch.from < s->to && s->from < a->stretch.to) ||
        holds_fade(a, s->from, s->to) || !app_transform_determinant(b->state.matrix)) {
      continue;
    }
    const AppPaint frame = {.clipped = 1,
                            .clip = s->port,
                            .shape_count = s->shape.kind != 0,
                            .shape = s->shape};
    int clips = b->state.clip_count;
    if (!command_clip(b, &frame)) {
      return 0;
    }
    *open = (Slide){.slide = s, .depth = depth, .clips = b->state.clip_count - clips};
    open->motion = motion_add(b, s->pose, s->count, UINT64_C(1) << APP_GLIDE_OWNER,
                              b->state.matrix, 0);
    if (open->motion < 0) {
      return 0;
    }
    b->sliding = 1;
    b->slide = s;
    float least[2] = {0, 0}, most[2] = {0, 0};
    GpuMotion *list = &b->scene->motions[open->motion];
    const AppFollow *f = &s->follow;
    if (f->gesture) {
      list->follows = 1;
      b->scene->follow = slide_window(s);
      f = &b->scene->follow;
      least[f->down] = (float)(f->offset - f->most);
      most[f->down] = (float)(f->offset - f->least);
    } else if (s->glide.curve.running) {
      b->scene->glide = s->glide;
      b->scene->glide_list = open->motion + 1;
    }
    list->axis = f->down ? 5 : 4;
    list->offset = f->offset;
    list->least = f->least;
    list->most = f->most;
    for (int j = 1; j < s->count; j++) {
      for (int k = 0; k < 2; k++) {
        least[k] = fminf(least[k], s->pose[j].transform[4 + k]);
        most[k] = fmaxf(most[k], s->pose[j].transform[4 + k]);
      }
    }
    open->reach[0] = s->port.x - most[0];
    open->reach[1] = s->port.y - most[1];
    open->reach[2] = s->port.x + s->port.w - least[0];
    open->reach[3] = s->port.y + s->port.h - least[1];
  }
  return 1;
}

/* Whether a box can come into sight. Shadows may reach out of it. */
static int comes(const Slide *open, float x, float y, float w, float h) {
  enum { AROUND = 64 };

  return x - AROUND < open->reach[2] && x + w + AROUND > open->reach[0] &&
         y - AROUND < open->reach[3] && y + h + AROUND > open->reach[1];
}

/* Gives the paint AT of sliding contents the clip that moves with them. Returns 0 if it
 * stays out of sight all the way. */
static int slide_paint(const App *a, int at, Slide *open, AppPaint *p) {
  const AppSlide *s = open->slide;
  while (open->clip < s->clip_count && s->clip[open->clip].index < at) {
    open->clip++;
  }
  const AppShape *own = &p->shape, *frame = &s->shape;
  if (frame->kind && own->kind == frame->kind && own->x == frame->x &&
      own->y == frame->y && own->w == frame->w && own->h == frame->h &&
      own->radius == frame->radius) {
    p->shape_count = 0;
  }
  p->clipped = open->clip < s->clip_count && s->clip[open->clip].index == at;
  if (p->clipped) {
    p->clip = s->clip[open->clip].clip;
    p->clip.x += s->clip_x;
    p->clip.y += s->clip_y;
    if (!comes(open, p->clip.x, p->clip.y, p->clip.w, p->clip.h)) {
      return p->kind == PaintTransformBegin || p->kind == PaintOpacityBegin;
    }
  }
  int n = p->index;
  if (p->kind == PaintRect && n >= 0 && n < a->nrect) {
    const AppRect *r = &a->rect[n];
    return comes(open, r->x, r->y, r->w, r->h);
  }
  if (p->kind == PaintImage && n >= 0 && n < a->nimage) {
    const AppImage *r = &a->image[n];
    return comes(open, r->x, r->y, r->w, r->h);
  }
  if (p->kind == PaintText && n >= 0 && n < a->ntext) {
    /* It has no width of its own. */
    const AppText *t = &a->text[n];
    return comes(open, open->reach[0], t->y, 0, 2 * t->size);
  }
  return 1;
}

double gpu_scene_time(const GpuScene *s) {
  return s->time;
}

void gpu_scene_output(const GpuScene *scene, int *width, int *height) {
  const GpuCapture *capture = &scene->capture;
  int sized = capture->output_width > 0 && capture->output_height > 0;
  *width = sized ? capture->output_width : scene->width;
  *height = sized ? capture->output_height : scene->height;
}

void gpu_hold_add(GpuHold *hold, int owner, double time) {
  hold->owners |= UINT64_C(1) << owner;
  hold->time[owner] = time;
}

/* TIME, or earlier when a value behind M was stopped before. */
static double held(const GpuMotion *m, double time, const GpuHold *hold) {
  uint64_t stopped = hold ? hold->owners & m->owners : 0;
  for (int i = 0; stopped; i++, stopped >>= 1) {
    if (stopped & 1) {
      time = fmin(time, hold->time[i]);
    }
  }
  return time;
}

static double motion_until(const GpuScene *s, const GpuHold *hold, double shown) {
  double until = 0;
  for (size_t i = 0; i < s->motion_count; i++) {
    const GpuMotion *m = &s->motions[i];
    if (!m->follows) {
      until = fmax(until, held(m, s->poses[m->pose + m->count - 1].time, hold));
    } else if (m->axis) {
      /* The thumb follows this same list and ends at the same instant. */
      float shift = m->now.transform[m->axis];
      double end = follow_until(&s->follow, hold, shown, shift);
      /* The input clock dates a sample, not its delivery. A delayed move or
       * lift can change the pose even after its timestamp has passed. Only
       * wake for an actual change, including rounding and list limits. */
      if (end <= shown && isfinite(shown)) {
        const GpuFinger *finger = follow_finger(&s->follow, hold);
        if (finger && follow_shift(&s->follow, finger, shown) != shift) {
          return INFINITY;
        }
      }
      until = fmax(until, end);
    }
  }
  return until;
}

/* Only a fresh sample for this gesture can replace a pending UI frame. */
int gpu_scene_has_input(const GpuScene *s, const GpuHold *hold, double shown) {
  const GpuFinger *finger = follow_finger(&s->follow, hold);
  if (!finger || finger->stopped) {
    return 0;
  }
  if (finger->time > shown) {
    return 1;
  }
  /* Batched touch events can arrive after their sample time. During a drag
   * the new position is just as usable as an on-time sample. A released
   * glide, in contrast, changes with time even without another event. */
  if (!finger->released) {
    for (size_t i = 0; i < s->motion_count; i++) {
      const GpuMotion *m = &s->motions[i];
      if (m->follows && m->axis) {
        return follow_shift(&s->follow, finger, shown) != m->now.transform[m->axis];
      }
    }
  }
  return 0;
}

/* Sleep through a scrollbar's hold time unless another view is still moving. */
double gpu_scene_next_change(const GpuScene *s, const GpuHold *hold, double shown) {
  if (motion_until(s, hold, shown) > shown) {
    return shown;
  }
  double next = INFINITY;
  for (size_t i = 0; i < s->fade_count; i++) {
    if (s->fades[i].to > shown) {
      next = fmin(next, s->fades[i].from);
    }
  }
  return fmax(shown, next);
}

double gpu_scene_moves_until(const GpuScene *s, const GpuHold *hold) {
  double until = motion_until(s, hold, -INFINITY);
  for (size_t i = 0; i < s->fade_count; i++) {
    until = fmax(until, s->fades[i].to);
  }
  return until;
}

/* OUT = A after B, with the precision a small scale needs. */
static void compose(const double *a, const double *b, double *out) {
  double m[6] = {a[0] * b[0] + a[2] * b[1],        a[1] * b[0] + a[3] * b[1],
                 a[0] * b[2] + a[2] * b[3],        a[1] * b[2] + a[3] * b[3],
                 a[0] * b[4] + a[2] * b[5] + a[4], a[1] * b[4] + a[3] * b[5] + a[5]};
  memcpy(out, m, sizeof m);
}

static int invert(const double *m, double *out) {
  double d = m[0] * m[3] - m[1] * m[2];
  if (!d) {
    return 0;
  }
  double r[6] = {m[3] / d, -m[1] / d, -m[2] / d, m[0] / d, 0, 0};
  r[4] = -(r[0] * m[4] + r[2] * m[5]);
  r[5] = -(r[1] * m[4] + r[3] * m[5]);
  memcpy(out, r, sizeof r);
  return 1;
}

/* A group that is only shifted was recorded on whole pixels. Move it by whole pixels
 * too, to where a scene of its new place records it. A group in a group can be one
 * pixel off, as each is rounded on its own. */
static void whole_step(const GpuScene *s, const GpuMotion *m, const AppPose *to,
                       double *step) {
  const float *o = m->outer, *a = m->now.transform, *b = to->transform;
  double scale = s->capture.scale;
  for (int i = 0; i < 4; i++) {
    float same = i == 0 || i == 3;
    if (o[i] != same || a[i] != same || b[i] != same) {
      return;
    }
  }
  for (int i = 4; i < 6; i++) {
    step[i] = (round((o[i] + b[i]) * scale) - round((o[i] + a[i]) * scale)) / scale;
  }
}

/* A translation preserves every extremum, even for rotated rows. Apply the
 * same rounded sum to vertices and bounds without scanning six corners again. */
static void translate_batch(GpuScene *s, const GpuBatch *g, const double *step) {
  for (int v = g->first; v < g->first + g->count; v += 6) {
    float *bounds = s->quads[v / 6].bounds;
    for (int axis = 0; axis < 2; axis++) {
      double distance = step[4 + axis];
      if (distance == 0) {
        continue;
      }
      for (int i = v; i < v + 6; i++) {
        float *p = &s->vertices[i].position[axis];
        *p = (float)(*p + distance);
      }
      bounds[axis] = (float)(bounds[axis] + distance);
      bounds[axis + 2] = (float)(bounds[axis + 2] + distance);
    }
  }
}

static int motion_apply(GpuScene *s, GpuMotion *m, const AppPose *to) {
  double from[6], next[6], outer[6], back[6], step[6], undo[6];
  for (int i = 0; i < 6; i++) {
    from[i] = m->now.transform[i];
    next[i] = to->transform[i];
    outer[i] = m->outer[i];
  }
  if (!invert(outer, back) || !invert(from, from)) {
    return 0;
  }
  compose(from, back, step);
  compose(next, step, step);
  compose(outer, step, step);
  /* Bar geometry, unlike the list's rows, is recorded at fractional positions. */
  if (!m->thumb[0] && !m->thumb[1]) {
    whole_step(s, m, to, step);
  }
  static const double rest[6] = {1, 0, 0, 1, 0, 0};
  if (to->opacity == m->now.opacity && !memcmp(step, rest, sizeof rest)) {
    m->now = *to; /* less than a pixel */
    return 0;
  }
  int shift = step[0] == 1 && step[1] == 0 && step[2] == 0 && step[3] == 1;
  int flat = !shift && !invert(step, undo);
  for (int i = m->first; i < m->end; i++) {
    GpuBatch *g = &s->batches[i];
    g->dirty = 1;
    for (int k = m->clips; k < g->clip_count; k++) {
      GpuClip *c = &g->clips[k];
      if (shift) {
        float *a = c->inverse;
        a[4] = (float)(a[4] - (a[0] * step[4] + a[2] * step[5]));
        a[5] = (float)(a[5] - (a[1] * step[4] + a[3] * step[5]));
        continue;
      }
      double inverse[6];
      for (int j = 0; j < 6; j++) {
        inverse[j] = c->inverse[j];
      }
      if (flat) {
        c->box[2] = c->box[3] = -1;
        continue;
      }
      compose(inverse, undo, inverse);
      for (int j = 0; j < 6; j++) {
        c->inverse[j] = (float)inverse[j];
      }
    }
    if (g->kind == GPU_GROUP_END) {
      continue;
    }
    if (shift) {
      translate_batch(s, g, step);
      continue;
    }
    for (int v = g->first; v < g->first + g->count; v++) {
      float *p = s->vertices[v].position;
      double x = p[0], y = p[1];
      p[0] = (float)(step[0] * x + step[2] * y + step[4]);
      p[1] = (float)(step[1] * x + step[3] * y + step[5]);
      if (v % 6 == 5) {
        quad_bounds(s, v - 5);
      }
    }
  }
  /* Groups inside have moved along. */
  for (GpuMotion *in = m + 1; in < s->motions + s->motion_count; in++) {
    if (in->first < m->end) {
      double matrix[6];
      for (int i = 0; i < 6; i++) {
        matrix[i] = in->outer[i];
      }
      compose(step, matrix, matrix);
      for (int i = 0; i < 6; i++) {
        in->outer[i] = (float)matrix[i];
      }
    }
  }
  if (m->fade >= 0) {
    GpuBatch *end = &s->batches[s->batches[m->fade].end];
    end->dirty = 1;
    for (int v = end->first; v < end->first + end->count; v++) {
      for (int k = 0; k < 4; k++) {
        s->vertices[v].color[k] = to->opacity;
      }
    }
  }
  m->now = *to;
  return 1;
}

/* Opacity groups cover what they hold, wherever that is now. */
static void regroup(GpuScene *s) {
  float bounds[GPU_MAX_GROUPS + 1][4];
  int open[GPU_MAX_GROUPS + 1], depth = 0;
  float span[2];
  gpu_scene_span(s, span);
  for (size_t i = 0; i < s->batch_count; i++) {
    GpuBatch *g = &s->batches[i];
    if (g->kind == GPU_GROUP_BEGIN) {
      open[++depth] = (int)i;
      bounds[depth][0] = bounds[depth][1] = INFINITY;
      bounds[depth][2] = bounds[depth][3] = -INFINITY;
      continue;
    }
    if (g->kind == GPU_GROUP_END) {
      float *area = s->batches[open[depth--]].bounds;
      if (!g->stretched) {
        g->dirty = 1;
        group_area(s, &s->batches[open[depth + 1]], bounds[depth + 1], area);
      }
      if (g->count && !g->stretched) {
        GpuVertex *v = s->vertices + g->first;
        float uv[4];
        group_uv(uv, area, span);
        GpuVertex style = *v;
        style.box[0] = area[0];
        style.box[1] = area[1];
        style.box[2] = area[2] - area[0];
        style.box[3] = area[3] - area[1];
        place_quad(v, identity, area, uv, style);
        quad_bounds(s, g->first);
      }
    }
    for (int v = g->first; depth && v < g->first + g->count; v += 6) {
      include_bounds(bounds[depth], s->quads[v / 6].bounds);
    }
  }
}

/* Two captures interpolate between different rounded samples. At a press,
 * solve the original glide once so both lists and their thumbs stop exactly
 * where the UI handles the touch. Stay inside the captured time range. */
static int caught_glide(const GpuScene *s, double time, const GpuHold *hold,
                        AppPose *at) {
  if (!s->glide_list || !hold || !(hold->owners & (UINT64_C(1) << APP_GLIDE_OWNER))) {
    return -1;
  }
  const GpuMotion *list = &s->motions[s->glide_list - 1];
  const AppPose *poses = s->poses + list->pose;
  double stop = hold->time[APP_GLIDE_OWNER];
  if (time < stop || stop <= poses[0].time || stop >= poses[list->count - 1].time ||
      stop < s->glide.curve.since) {
    return -1;
  }
  AppGlide glide = s->glide;
  ui_glide_move(&glide.curve, stop);
  *at = poses[0];
  at->time = stop;
  at->transform[list->axis] =
      app_glide_shift(&glide, list->offset, list->least, list->most);
  return list->pose;
}

int gpu_scene_move(GpuScene *s, double time, const GpuHold *hold) {
  int moved = 0;
  /* One finger controls both the list and its thumb. Solve the glide once. */
  const GpuFinger *finger = follow_finger(&s->follow, hold);
  float shift = finger ? follow_shift(&s->follow, finger, time) : 0;
  AppPose caught;
  int pose = caught_glide(s, time, hold, &caught);
  /* Inner groups come later and move within the place their outer one still has. */
  for (size_t i = s->motion_count; i-- > 0;) {
    GpuMotion *m = &s->motions[i];
    AppPose to = m->pose == pose
                     ? caught
                     : app_motion_at(s->poses + m->pose, m->count, held(m, time, hold));
    if (m->follows) {
      if (!finger) {
        /* Later touches displaced this gesture. Keep its last displayed place. */
        continue;
      }
      to.transform[s->follow.down ? 5 : 4] = shift;
    }
    if (m->thumb[0] || m->thumb[1]) {
      /* The contents translate opposite to the scroll offset. */
      to.transform[4] *= -m->thumb[0];
      to.transform[5] *= -m->thumb[1];
    }
    if (to.opacity != m->now.opacity ||
        memcmp(to.transform, m->now.transform, sizeof to.transform)) {
      moved |= motion_apply(s, m, &to);
    }
  }
  int faded = 0;
  for (size_t i = 0; i < s->fade_count; i++) {
    faded |= fade_apply(s, &s->fades[i], time);
  }
  if (!moved && !faded) {
    return 0;
  }
  if (moved) {
    regroup(s);
  }
  finish(s);
  s->fade_base = moved ? 0 : s->id;
  s->id = __atomic_add_fetch(&scene_ids, 1, __ATOMIC_RELAXED);
  return 1;
}

static int paint(GpuBuilder *b, const App *a, const AppPaint *p) {
  GpuScene *s = b->scene;
  int n = p->index;
  switch (p->kind) {
  case PaintRect:
    return n >= 0 && n < a->nrect ? box(b, &a->rect[n])
                                  : fail(b, "invalid rect paint index");
  case PaintText:
    if (n < 0 || n >= a->ntext) {
      return fail(b, "invalid text paint index");
    }
    if (!s->capture.text) {
      return fail(b, "text provider unavailable");
    }
    return s->capture.text(s->capture.user, b, &a->text[n]);
  case PaintButton: {
    if (n < 0 || n >= a->nbutton) {
      return fail(b, "invalid button paint index");
    }
    if (!s->capture.button) {
      return fail(b, "button provider unavailable");
    }
    const AppButton *btn = &a->button[n];
    AppRect face = {.x = btn->x,
                    .y = btn->y,
                    .w = btn->w,
                    .h = btn->h,
                    .radius = btn->radius,
                    .color = STYLE_TRANSPARENT,
                    .border_color = STYLE_TRANSPARENT,
                    .shadows = btn->shadows};
    if (!btn->appearance.kind) {
      face.color = btn->color;
      face.border = btn->border;
      face.border_color = btn->border_color;
      face.css_box = btn->css_box;
      face.background_gradient = btn->background_gradient;
    }
    return box(b, &face) && s->capture.button(s->capture.user, b, btn);
  }
  case PaintImage:
    if (n < 0 || n >= a->nimage) {
      return fail(b, "invalid image paint index");
    }
    if (a->image[n].scene3d) {
      return three(b, &a->image[n]);
    }
    if (!s->capture.image) {
      return fail(b, "image/SVG provider unavailable");
    }
    return s->capture.image(s->capture.user, b, &a->image[n]);
  case PaintBackdrop: {
    static const float uv[4] = {0, 0, 1, 1};
    float alpha = (n & 255) / 255.f, c[4] = {((unsigned)n >> 24) / 255.f * alpha,
                                             ((n >> 16) & 255) / 255.f * alpha,
                                             ((n >> 8) & 255) / 255.f * alpha, alpha};
    return quad(b, -1, 0, 0, a->w, a->h, 0, 0, 0, c, uv);
  }
  default:
    return fail(b, "unknown paint kind");
  }
}

static int bars(GpuBuilder *b, const App *a, int after, const Slide *ending) {
  for (int i = 0; i < a->nbar; i++) {
    const AppScrollbar *s = &a->bar[i];
    if (s->after != after) {
      continue;
    }
    if (!gpu_builder_push(b, NULL, &s->clip)) {
      return 0;
    }
    /* Keep the track fixed. Only the thumb shares the closing list's glide or
     * finger, including the moment a new touch stops it. */
    int at = -1;
    if (ending && ending->slide->from == s->from && (s->travel[0] || s->travel[1])) {
      const GpuMotion *list = &b->scene->motions[ending->motion];
      at = motion_range(b, list->pose, list->count, list->owners, b->state.matrix, 0);
      if (at < 0) {
        return 0;
      }
      GpuMotion *thumb = &b->scene->motions[at];
      thumb->follows = b->scene->motions[ending->motion].follows;
      memcpy(thumb->thumb, s->travel, sizeof thumb->thumb);
    }
    size_t first = b->scene->vertex_count;
    if (!gpu_builder_round_fill(b, s->x, s->y, s->w, s->h, 0, s->color) ||
        !fade_vertices(b, first, b->scene->time, s->fade_from, s->fade_to, 1)) {
      return 0;
    }
    if (at >= 0) {
      b->scene->motions[at].end = (int)b->scene->batch_count;
      b->split = 1;
    }
    gpu_builder_pop(b);
  }
  return 1;
}

/* The matrix only stretches, so that the circle keeps its winding on every side. */
static int glows(GpuBuilder *b, const App *a, int after) {
  for (int i = 0; i < 2; i++) {
    const AppGlow *g = &a->glow[i];
    if (!g->color || g->after != after || g->reach <= 0) {
      continue;
    }
    int down = g->side == 0 || g->side == 2, far = g->side == 1 || g->side == 2;
    float length = down ? g->box.w : g->box.h, depth = g->depth, r = g->radius;
    float along = length / 2 + g->shift - r;
    float in = far ? -depth : depth - 2 * r, edge = far ? -depth : 0;
    float x = g->box.x + (g->side == 1 ? g->box.w : 0);
    float y = g->box.y + (g->side == 2 ? g->box.h : 0);
    float matrix[] = {down ? 1 : g->reach, 0, 0, down ? g->reach : 1, x, y};
    int ok = gpu_builder_push(b, NULL, &g->clip) && gpu_builder_push(b, matrix, NULL) &&
             clip(b, down ? 0 : edge, down ? edge : 0, down ? length : depth,
                  down ? depth : length, 0, 0) &&
             gpu_builder_round_fill(b, down ? along : in, down ? in : along, 2 * r,
                                    2 * r, r, g->color);
    if (!ok) {
      return 0;
    }
    gpu_builder_pop(b);
    gpu_builder_pop(b);
  }
  return 1;
}

GpuScene *gpu_scene_capture(const App *a, const GpuCapture *capture, char *error,
                            size_t capacity) {
  if (capacity) {
    error[0] = 0;
  }
  if (!a || a->nrect < 0 || a->nrect > MAX_RECT || a->nbutton < 0 ||
      a->nbutton > MAX_BUTTON || a->ntext < 0 || a->ntext > MAX_TEXT || a->nimage < 0 ||
      a->nimage > MAX_IMAGE || a->w <= 0 || a->h <= 0 || a->npaint < 0 ||
      a->npaint > MAX_PAINT) {
    if (capacity) {
      snprintf(error, capacity, "invalid App scene");
    }
    return NULL;
  }
  GpuScene *s = scene_acquire();
  if (!s) {
    if (capacity) {
      snprintf(error, capacity, "scene allocation failed");
    }
    return NULL;
  }
  s->id = __atomic_add_fetch(&scene_ids, 1, __ATOMIC_RELAXED);
  s->capture_id = s->id;
  pages_lock();
  glyph_pages.frame++;
  pages_unlock();
  int picture = capture && capture->picture;
  s->width = picture ? a->picture.box.w : a->w;
  s->height = picture ? a->picture.box.h : a->h;
  s->time = a->ahead ? a->ahead->time : 0;
  rgb(a->bg, s->background);
  if (capture) {
    s->capture = *capture;
  } else {
    memset(&s->capture, 0, sizeof s->capture);
  }
  if (!s->capture.scale) {
    s->capture.scale = 1;
  }
  if (!(s->capture.scale > 0 && s->capture.scale <= 16)) {
    gpu_scene_destroy(s);
    if (capacity) {
      snprintf(error, capacity, "invalid capture scale");
    }
    return NULL;
  }
  GpuBuilder b;
  b.scene = s;
  b.state.clip_count = 0;
  memcpy(b.state.matrix, identity, sizeof identity);
  b.error = error;
  b.error_size = capacity;
  b.failed = 0;
  b.atlas[0].page = b.atlas[1].page = b.glyphs.page = -1;
  memset(b.glyph_slot, 0, sizeof b.glyph_slot);
  memset(b.image_bucket, 0, sizeof b.image_bucket);
  b.placed = s->placed;
  b.placed_count = 0;
  b.placed_capacity = s->placed_capacity;
  b.push_count = 0;
  b.contrast = 0;
  b.pad = 0;
  b.whole = NULL;
  b.sweep = 0;
  b.source = 0;
  b.split = b.moving = b.sliding = 0;
  b.fade[0] = b.fade[1] = b.fade[2] = 0;
  b.slide = NULL;
  b.group_count = 0;
  State stack[GPU_MAX_GROUPS];
  int motion[GPU_MAX_GROUPS];
  int depth = 0;
  Slide open = {0};
  unsigned fading = 0; /* The fades of the scene that began. */
  if (picture) {
    b.state.matrix[4] = -a->picture.box.x;
    b.state.matrix[5] = -a->picture.box.y;
  }
  int first = picture ? a->picture.from : 0;
  int limit = picture ? a->picture.to : a->npaint + 1;
  for (int i = first; i < limit && !b.failed; i++) {
    if (!picture && a->editor.visible && i == a->editor.paint_after &&
        (!s->capture.editor || !s->capture.editor(s->capture.user, &b, &a->editor))) {
      fail(&b, "editor provider failed or unavailable");
      break;
    }
    int stretches = a->stretch.amount && a->stretch.from < a->stretch.to;
    int ending = open.slide && open.slide->to == i;
    if (ending) {
      slide_end(&b, &open);
    }
    if (!picture && !fades_end(&b, a, i, &fading)) {
      break;
    }
    if (!picture && !bars(&b, a, i, ending ? &open : NULL)) {
      break;
    }
    if (ending) {
      open.slide = NULL;
    }
    if (!picture &&
        ((stretches && i == a->stretch.to && !stretch_end(&b, &a->stretch)) ||
         !glows(&b, a, i) ||
         (stretches && i == a->stretch.from && !stretch_begin(&b, &a->stretch)) ||
         !fades_begin(&b, a, i, &fading) || !slide_begin(&b, a, i, depth, &open))) {
      break;
    }
    if (i == a->npaint) {
      break;
    }
    if (!picture && i >= a->picture.from && i < a->picture.to) {
      continue;
    }
    const AppPaint *p = &a->paint[i];
    AppPaint sliding;
    if (open.slide && depth == open.depth && p->kind != PaintOpacityEnd) {
      sliding = *p;
      p = &sliding;
      if (!slide_paint(a, i, &open, &sliding)) {
        continue;
      }
    }
    if (p->kind == PaintTransformEnd) {
      if (!depth) {
        fail(&b, "unbalanced transform end");
        break;
      }
      state_copy(&b.state, &stack[--depth]);
      if (motion[depth] >= 0) {
        s->motions[motion[depth]].end = (int)s->batch_count;
        b.split = 1;
        b.moving--;
      }
      continue;
    }
    if (p->kind == PaintOpacityEnd) {
      group_end(&b);
      continue;
    }
    int saved_clips = b.state.clip_count;
    if (!command_clip(&b, p)) {
      break;
    }
    if (p->kind == PaintTransformBegin) {
      if (!app_transform_group(p)) {
        b.state.clip_count = saved_clips;
        continue;
      }
      if (depth == GPU_MAX_GROUPS) {
        fail(&b, "transform nesting exceeded");
        break;
      }
      State *frame = &stack[depth++];
      memcpy(frame->matrix, b.state.matrix, sizeof frame->matrix);
      frame->clip_count = saved_clips;
      if (saved_clips) {
        memcpy(frame->clips, b.state.clips, (size_t)saved_clips * sizeof(GpuClip));
      }
      motion[depth - 1] = motion_begin(&b, a, p, frame->matrix, &a->paint[i + 1]);
      app_transform_multiply(frame->matrix, p->transform, b.state.matrix);
      continue;
    }
    if (p->kind == PaintOpacityBegin) {
      group_begin(&b, p->index, p->effect);
    } else if (!paint(&b, a, p)) {
      fail(&b, "capture provider failed");
    }
    b.state.clip_count = saved_clips;
  }
  if (!b.failed && (depth || b.group_count || b.push_count)) {
    fail(&b, "unclosed scene group");
  }
  page_close(&b, &b.atlas[0]);
  page_close(&b, &b.atlas[1]);
  glyph_page_close(&b);
  for (size_t i = 0; i < b.placed_count; i++) {
    gpu_image_release(b.placed[i].image);
  }
  s->placed = b.placed;
  s->placed_capacity = b.placed_capacity;
  if (b.failed) {
    gpu_scene_destroy(s);
    return NULL;
  }
  for (size_t i = 0; i < s->texture_count; i++) {
    GpuTexture *t = &s->textures[i];
    if (!t->image) {
      t->hash =
          hash(t->pixels, (size_t)t->width * t->height * gpu_pixel_bytes(t->mask));
    }
  }
  finish(s);
  return s;
}
