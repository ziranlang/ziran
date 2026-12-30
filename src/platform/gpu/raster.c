/* The scene's compositor on the CPU. It computes what renderer.c's general and
 * simple fragment programs compute, for the same pixels, and blends as its blend
 * state does, so the two agree to a step or two of rounding (tests/gpu_raster_test.c
 * holds them to that). Clip settling and damage follow renderer.c as well; a frame
 * here always keeps its last contents, as a buffer of age 1 does there. */
#include "effect_cpu.h"
#include "raster.h"
#include "internal.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  uint64_t key;
  size_t index;
} Key;

typedef struct {
  uint32_t *pixels;
  int w, h;
} Layer;

struct GpuRaster {
  uint64_t drawn_id;
  int output_w, output_h;
  uint32_t *frame;
  int frame_w, frame_h;
  Layer layers[GPU_MAX_GROUPS];
  GpuQuad *previous;
  size_t previous_count, previous_capacity;
  Key *keys;
  size_t keys_capacity;
  size_t *match;
  size_t match_capacity;
  int previous_valid, previous_w, previous_h;
  float previous_background[4], previous_span[2], previous_gamma[4];
  int damaged, damage[4];
  char error[256];
};

/* A byte as the GPU reads a normalized channel. */
static inline float unit(unsigned char value) {
  return value / 255.f;
}

static int fail(GpuRaster *r, const char *s) {
  snprintf(r->error, sizeof r->error, "%s", s);
  return -1;
}

static inline int byte(float v) {
  return v <= 0 ? 0 : v >= 1 ? 255 : (int)(v * 255 + .5f);
}

static inline uint32_t pack(float r, float g, float b, float a) {
  return (uint32_t)byte(a) << 24 | (uint32_t)byte(r) << 16 | (uint32_t)byte(g) << 8 |
         (uint32_t)byte(b);
}

/* ---- What the batches may touch (renderer.c's settle_clips) ------------------- */

typedef struct {
  int keep[GPU_MAX_CLIPS], count; /* clips left to the per-pixel program */
  int area[4];                    /* left, top, right and bottom pixel */
  int cut;                        /* AREA does the other clips' work */
  int plain;                      /* the simple program draws the batch */
} Clipping;

static int clean_edge(float edge, float first, float *at) {
  *at = edge <= first + .001f ? first : roundf(edge);
  return edge <= first + .001f || fabsf(edge - *at) < .001f;
}

static void settle_clips(const GpuScene *s, const GpuBatch *b, float sx, float sy,
                         int w, int h, Clipping *out) {
  float see[4] = {fmaxf(0, ceilf(b->extent[0] * sx - .5f)),
                  fmaxf(0, ceilf(b->extent[1] * sy - .5f)),
                  fminf((float)w, floorf(b->extent[2] * sx + .5f)),
                  fminf((float)h, floorf(b->extent[3] * sy + .5f))};
  float area[4] = {see[0], see[1], see[2], see[3]};
  out->count = 0;
  for (int i = 0; i < b->clip_count; i++) {
    const GpuClip *c = &b->clips[i];
    const float *m = c->inverse;
    if (m[1] != 0 || m[2] != 0 || !(m[0] > 0 && m[3] > 0)) {
      out->keep[out->count++] = i;
      continue;
    }
    float edge[4] = {(c->box[0] - m[4]) / m[0] * sx, (c->box[1] - m[5]) / m[3] * sy,
                     (c->box[0] + c->box[2] - m[4]) / m[0] * sx,
                     (c->box[1] + c->box[3] - m[5]) / m[3] * sy};
    float rx = c->radius / m[0] * sx, ry = c->radius / m[3] * sy;
    int across = edge[0] <= see[0] && edge[2] >= see[2];
    int down = edge[1] <= see[1] && edge[3] >= see[3];
    int plain = c->kind < 1.5f && c->box[2] > 0 && c->box[3] > 0;
    float at[4];
    if (c->radius > 0) {
      plain &= across && down &&
               ((edge[0] + rx <= see[0] && edge[2] - rx >= see[2]) ||
                (edge[1] + ry <= see[1] && edge[3] - ry >= see[3]));
    }
    plain &= clean_edge(edge[0], see[0], &at[0]) & clean_edge(edge[1], see[1], &at[1]) &
             clean_edge(-edge[2], -see[2], &at[2]) &
             clean_edge(-edge[3], -see[3], &at[3]);
    if (!plain) {
      out->keep[out->count++] = i;
      at[0] = floorf(edge[0] - 1);
      at[1] = floorf(edge[1] - 1);
      at[2] = floorf(-edge[2] - 1);
      at[3] = floorf(-edge[3] - 1);
    }
    area[0] = fmaxf(area[0], at[0]);
    area[1] = fmaxf(area[1], at[1]);
    area[2] = fminf(area[2], -at[2]);
    area[3] = fminf(area[3], -at[3]);
  }
  out->cut = memcmp(area, see, sizeof area) != 0;
  for (int k = 0; k < 4; k++) {
    out->area[k] = (int)area[k];
  }
  out->plain = b->simple && !out->count;
  for (int v = b->first; out->plain && b->clip_count && v < b->first + b->count;
       v += 6) {
    const float *q = s->quads[v / 6].bounds;
    float at;
    out->plain =
        clean_edge(q[0] * sx, see[0], &at) && clean_edge(q[1] * sy, see[1], &at) &&
        clean_edge(-q[2] * sx, -see[2], &at) && clean_edge(-q[3] * sy, -see[3], &at);
  }
}

/* ---- The fragment program -------------------------------------------------------- */

typedef struct {
  uint32_t *px; /* the target, W pixels a row */
  int w, h;
  int area[4]; /* left, top, right and bottom: the pixels the batch may touch */
  float sx, sy;
  const float *gamma;
  int simple;
  const GpuClip *clips[GPU_MAX_CLIPS];
  int clip_count;
  const unsigned char *tex; /* NULL, the scene's pixels or a layer's words */
  int tw, th, tbytes, layer;
  /* Text coverage by byte for the last tint and contrast. */
  float lut_key[6], lut[4][256];
  int lut_ready;
} Pass;

typedef struct {
  const GpuVertex *v;
  /* Pixel centre X, Y to local and texture coordinates: o + x * X + y * Y. */
  float lo[2], lx[2], ly[2], uo[2], ux[2], uy[2];
  int kind; /* 0 colour, 1 colour texture, 2 mask, 3 text */
  float r, inner[4], r2;
  int hole;
  float sweep, cw, sw, ch, sh;
  float k, f[4];
} Quad;

/* Signed distance to a rounded box. */
static inline float box_distance(float px, float py, const float *b, float r) {
  float qx = fabsf(px - b[0] - b[2] * .5f) - b[2] * .5f + r;
  float qy = fabsf(py - b[1] - b[3] * .5f) - b[3] * .5f + r;
  float mx = fmaxf(qx, 0), my = fmaxf(qy, 0);
  return sqrtf(mx * mx + my * my) + fminf(fmaxf(qx, qy), 0) - r;
}

/* The shader's coverage(): AA is the length of the distance's change per pixel. */
static inline float coverage(float d, float aa) {
  float c = .5f - d / fmaxf(aa, .001f);
  return c < 0 ? 0 : c > 1 ? 1 : c;
}

/* The distances whose coverage the program takes at local point PX, PY: the box's,
 * then its border's hole and the ring's sweep where the quad has them. */
static int distances(const Quad *q, float px, float py, float *d) {
  const float *b = q->v->box;
  int n = 0;
  d[n++] = box_distance(px, py, b, q->r);
  if (q->hole) {
    d[n++] = box_distance(px, py, q->inner, q->r2);
  }
  if (q->sweep > 0) {
    float vx = px - b[0] - b[2] * .5f, vy = py - b[1] - b[3] * .5f;
    float e = -vx * q->cw - vy * q->sw, m = vx * q->sh - vy * q->ch;
    d[n++] = q->sweep > 3.14159265f ? -fmaxf(fmaxf(vx, e), m) : -fminf(fminf(vx, e), m);
  }
  return n;
}

static inline int distances_at(const Quad *q, int x, int y, float *d) {
  float X = x + .5f, Y = y + .5f;
  return distances(q, q->lo[0] + q->lx[0] * X + q->ly[0] * Y,
                   q->lo[1] + q->lx[1] * X + q->ly[1] * Y, d);
}

/* The shader's boxCoverage(): AA is the box's own unit gradient at local point PX, PY
 * carried through the change of the position per pixel, the same on every GL. */
static float box_cover(const float *dx, const float *dy, float px, float py,
                       const float *b, float r) {
  float vx = px - b[0] - b[2] * .5f, vy = py - b[1] - b[3] * .5f;
  float qx = fabsf(vx) - b[2] * .5f + r, qy = fabsf(vy) - b[3] * .5f + r;
  /* Outside the arc quadrant the nearest edge is straight. A corner
   * clip covers most of its box this way, with an axis-aligned normal. */
  if (qx <= 0 || qy <= 0) {
    int axis = qx > qy ? 0 : 1;
    float aa = dy[axis] == 0   ? fabsf(dx[axis])
               : dx[axis] == 0 ? fabsf(dy[axis])
                               : hypotf(dx[axis], dy[axis]);
    return coverage((axis ? qy : qx) - r, aa);
  }
  /* Preserve subpixel differences when the distance to the arc center
   * nearly equals the radius. */
  double l = sqrt((double)qx * qx + (double)qy * qy);
  float gx = (float)((vx < 0 ? -qx : qx) / l);
  float gy = (float)((vy < 0 ? -qy : qy) / l);
  float aa = hypotf(gx * dx[0] + gy * dx[1], gx * dy[0] + gy * dy[1]);
  return coverage((float)(l - r), aa);
}

/* The quad's own shape at pixel X, Y. Box and border hole as box_cover(); the ring's
 * sweep takes the change of its distance from the 2 x 2 pixels the GPU shades
 * together, so this does too. */
static float shape_cover(const Pass *p, const Quad *q, int x, int y) {
  float X = x + .5f, Y = y + .5f;
  float px = q->lo[0] + q->lx[0] * X + q->ly[0] * Y;
  float py = q->lo[1] + q->lx[1] * X + q->ly[1] * Y;
  float cover = box_cover(q->lx, q->ly, px, py, q->v->box, q->r);
  if (q->hole) {
    cover *= 1 - box_cover(q->lx, q->ly, px, py, q->inner, q->r2);
  }
  if (q->sweep > 0) {
    float d[3], h0[3], h1[3], v1[3];
    int n = distances_at(q, x, y, d) - 1;
    /* Coarse derivatives, as ANGLE's Direct3D 11 takes them: one per 2 x 2 pixels,
     * from its first pixel, whose pairs of rows count from the bottom as GL's do. */
    int x0 = x & ~1, first = p->h - 1 - ((p->h - 1 - y) & ~1);
    distances_at(q, x0, first, h0);
    distances_at(q, x0 + 1, first, h1);
    distances_at(q, x0, first - 1, v1);
    cover *= coverage(d[n], hypotf(h1[n] - h0[n], v1[n] - h0[n]));
  }
  return cover;
}

/* Intersect two spans per row of upright rounded clips. The inner span
 * is fully covered. Outside the outer span every pixel is transparent.
 * Only the band between them needs the exact projected gradient. */
static void clipped_run(const Pass *p, float yc, int *start, int *end, int *x0,
                        int *x1) {
  float left = *start, right = *end, visible_left = *x0, visible_right = *x1;
  *end = *start;
  for (int i = 0; i < p->clip_count; i++) {
    const GpuClip *c = p->clips[i];
    const float *m = c->inverse, *b = c->box;
    if (c->kind > 1.5f || m[1] || m[2] || !(m[0] > 0 && m[3] > 0)) {
      return;
    }
    float margin = fmaxf(.001f, fmaxf(m[0] / p->sx, m[3] / p->sy));
    /* Allow for cancellation when a large translation puts a small box
     * on screen, including the radius subtraction in box_cover. */
    margin += 8 * FLT_EPSILON * (fabsf(m[4]) + fabsf(b[0]) + b[2] + c->radius);
    float y = m[3] * (yc / p->sy) + m[5];
    float depth = b[3] * .5f - fabsf(y - b[1] - b[3] * .5f);
    if (depth < margin) {
      return;
    }
    float inset = margin;
    if (depth < c->radius) {
      /* In local space the normal is a unit vector, so its projected
       * length cannot exceed the larger axis scale. Shrinking and growing
       * the radius by that bound brackets the antialiasing ramp. */
      double r = c->radius, dy = r - depth;
      double inner = r - margin, outer = r + margin;
      inset = (float)(r - sqrt((inner - dy) * (inner + dy)));
      float cut = (float)(r - sqrt((outer - dy) * (outer + dy)));
      visible_left = fmaxf(visible_left, (b[0] + cut - m[4]) / m[0] * p->sx);
      visible_right = fminf(visible_right, (b[0] + b[2] - cut - m[4]) / m[0] * p->sx);
    }
    left = fmaxf(left, (b[0] + inset - m[4]) / m[0] * p->sx);
    right = fminf(right, (b[0] + b[2] - inset - m[4]) / m[0] * p->sx);
    if (left >= right) {
      return;
    }
  }
  *x0 = (int)floorf(visible_left);
  *x1 = (int)ceilf(visible_right);
  *start = (int)ceilf(left);
  *end = (int)floorf(right);
}

/* Project each clip's gradient into physical pixels, as in fragment_source. */
static float clip_cover(const Pass *p, float X, float Y) {
  float cover = 1, x = X / p->sx, y = Y / p->sy;
  for (int i = 0; i < p->clip_count; i++) {
    const GpuClip *c = p->clips[i];
    const float *m = c->inverse;
    if (c->box[2] <= 0 || c->box[3] <= 0) {
      cover = 0;
    }
    float px = m[0] * x + m[2] * y + m[4], py = m[1] * x + m[3] * y + m[5];
    float dx[2] = {m[0] / p->sx, m[1] / p->sx}, dy[2] = {m[2] / p->sy, m[3] / p->sy};
    if (c->kind > 1.5f) {
      float ex = fmaxf(c->box[2], 1e-6f), ey = fmaxf(c->box[3], 1e-6f);
      float qx = (px - c->box[0] - ex * .5f) / (ex * .5f);
      float qy = (py - c->box[1] - ey * .5f) / (ey * .5f);
      float length = hypotf(qx, qy);
      if (length > 0) {
        float gx = 2 * qx / (length * ex), gy = 2 * qy / (length * ey);
        float aa = hypotf(gx * dx[0] + gy * dx[1], gx * dy[0] + gy * dy[1]);
        cover = fminf(cover, coverage(length - 1, aa));
      }
    } else {
      cover = fminf(cover, box_cover(dx, dy, px, py, c->box, c->radius));
    }
  }
  return cover;
}

/* One texel as the GPU reads it: red, green, blue and alpha. */
static inline void texel(const Pass *p, int x, int y, float *o) {
  x = x < 0 ? 0 : x >= p->tw ? p->tw - 1 : x;
  y = y < 0 ? 0 : y >= p->th ? p->th - 1 : y;
  if (p->layer) {
    uint32_t w = ((const uint32_t *)p->tex)[(size_t)y * p->tw + x];
    o[0] = unit(w >> 16 & 255), o[1] = unit(w >> 8 & 255), o[2] = unit(w & 255);
    o[3] = unit(w >> 24);
  } else if (p->tbytes == 1) {
    o[0] = unit(p->tex[(size_t)y * p->tw + x]), o[1] = o[2] = 0, o[3] = 1;
  } else {
    const unsigned char *t = p->tex + ((size_t)y * p->tw + x) * 4;
    o[0] = unit(t[0]), o[1] = unit(t[1]), o[2] = unit(t[2]), o[3] = unit(t[3]);
  }
}

/* GL_LINEAR with GL_CLAMP_TO_EDGE. A layer was drawn bottom row first. */
static void sample(const Pass *p, float u, float v, float *o) {
  if (p->layer) {
    v = 1 - v;
  }
  float x = u * p->tw - .5f, y = v * p->th - .5f;
  float fx = floorf(x), fy = floorf(y), ax = x - fx, ay = y - fy;
  int x0 = (int)fx, y0 = (int)fy;
  float a[4], b[4], c[4], d[4];
  texel(p, x0, y0, a);
  texel(p, x0 + 1, y0, b);
  texel(p, x0, y0 + 1, c);
  texel(p, x0 + 1, y0 + 1, d);
  for (int i = 0; i < 4; i++) {
    float top = a[i] + (b[i] - a[i]) * ax, bottom = c[i] + (d[i] - c[i]) * ax;
    o[i] = top + (bottom - top) * ay;
  }
}

/* textCover() of the shader for channel I of quad Q. */
static inline float text_cover(const Pass *p, const Quad *q, float a, int i) {
  const float *g = p->gamma;
  a = a * (q->k + 1) / (a * q->k + 1);
  float f = q->f[i];
  return a + a * (1 - a) * ((g[0] * f + g[1]) * a + g[2] * f + g[3]);
}

static void text_table(Pass *p, const Quad *q) {
  const float *t = q->v->color;
  float key[6] = {t[0], t[1], t[2], t[3], q->v->params[2], 0};
  if (p->lut_ready && !memcmp(key, p->lut_key, sizeof key)) {
    return;
  }
  for (int i = 0; i < 4; i++) {
    for (int k = 0; k < 256; k++) {
      p->lut[i][k] = text_cover(p, q, unit(k), i);
    }
  }
  memcpy(p->lut_key, key, sizeof key);
  p->lut_ready = 1;
}

/* Blends one fragment of quad Q whose coverage is COVER and texel S (NULL: none). */
static inline void fragment(const Pass *p, const Quad *q, uint32_t *d, float cover,
                            const float *s, const float *m) {
  const float *t = q->v->color;
  uint32_t w = *d;
  float dr = unit(w >> 16 & 255), dg = unit(w >> 8 & 255), db = unit(w & 255),
        da = unit(w >> 24);
  if (q->kind == 3) {
    float k[4];
    if (m) {
      memcpy(k, m, sizeof k);
    } else {
      for (int i = 0; i < 4; i++) {
        k[i] = text_cover(p, q, s[i], i);
      }
    }
    float c[4];
    for (int i = 0; i < 4; i++) {
      c[i] = fminf(1, fmaxf(0, t[i] * k[i] * cover));
      k[i] = fminf(1, fmaxf(0, k[i] * t[3] * cover));
    }
    *d = pack(c[0] + dr * (1 - k[0]), c[1] + dg * (1 - k[1]), c[2] + db * (1 - k[2]),
              c[3] + da * (1 - k[3]));
    return;
  }
  float c[4] = {t[0], t[1], t[2], t[3]};
  if (q->kind == 2) {
    for (int i = 0; i < 4; i++) {
      c[i] *= s[0];
    }
  } else if (q->kind == 1) {
    for (int i = 0; i < 4; i++) {
      c[i] *= s[i];
    }
  }
  for (int i = 0; i < 4; i++) {
    c[i] = fminf(1, fmaxf(0, c[i] * cover));
  }
  float inv = 1 - c[3];
  *d = pack(c[0] + dr * inv, c[1] + dg * inv, c[2] + db * inv, c[3] + da * inv);
}

/* A translucent solid span has one premultiplied source. Compute all four
   destination channels together in memory order (BGRA). Keep division and
   rounding in the same order as unit(), fragment() and byte(). */
static void blend_solid(const Pass *p, const Quad *q, uint32_t *row, int count,
                        float cover) {
#if defined(__x86_64__) && defined(__GNUC__) && defined(__SSE2__)
  if (count >= 4) {
    typedef float Channels __attribute__((vector_size(16)));
    const float *t = q->v->color;
    Channels color = {t[2], t[1], t[0], t[3]};
    for (int i = 0; i < 4; i++) {
      color[i] = fminf(1, fmaxf(0, color[i] * cover));
    }
    float k = 1 - color[3];
    Channels inv = {k, k, k, k}, scale = {255, 255, 255, 255},
             half = {.5f, .5f, .5f, .5f};
    for (int i = 0; i < count; i++) {
      __asm__("movd %0, %%xmm0\n\tpxor %%xmm1, %%xmm1\n\t"
              "punpcklbw %%xmm1, %%xmm0\n\tpunpcklwd %%xmm1, %%xmm0\n\t"
              "cvtdq2ps %%xmm0, %%xmm0\n\tdivps %1, %%xmm0\n\t"
              "mulps %2, %%xmm0\n\taddps %3, %%xmm0\n\t"
              "mulps %1, %%xmm0\n\taddps %4, %%xmm0\n\t"
              "cvttps2dq %%xmm0, %%xmm0\n\tpackssdw %%xmm0, %%xmm0\n\t"
              "packuswb %%xmm0, %%xmm0\n\tmovd %%xmm0, %0"
              : "+m"(row[i])
              : "x"(scale), "x"(inv), "x"(color), "x"(half)
              : "xmm0", "xmm1");
    }
    return;
  }
#endif
  for (int i = 0; i < count; i++) {
    fragment(p, q, row + i, cover, NULL, NULL);
  }
}

static int setup(const Pass *p, const GpuVertex *v, Quad *q) {
  const GpuVertex *v1 = v + 1, *v2 = v + 2;
  float q0[2] = {v->position[0] * p->sx, v->position[1] * p->sy};
  float e1[2] = {v1->position[0] * p->sx - q0[0], v1->position[1] * p->sy - q0[1]};
  float e2[2] = {v2->position[0] * p->sx - q0[0], v2->position[1] * p->sy - q0[1]};
  float det = e1[0] * e2[1] - e1[1] * e2[0];
  if (!(fabsf(det) > 1e-12f)) {
    return 0;
  }
  float ax = e2[1] / det, ay = -e2[0] / det, bx = -e1[1] / det, by = e1[0] / det;
  for (int i = 0; i < 2; i++) {
    float l1 = v1->local[i] - v->local[i], l2 = v2->local[i] - v->local[i];
    q->lx[i] = ax * l1 + bx * l2;
    q->ly[i] = ay * l1 + by * l2;
    q->lo[i] = v->local[i] - q->lx[i] * q0[0] - q->ly[i] * q0[1];
    float u1 = v1->uv[i] - v->uv[i], u2 = v2->uv[i] - v->uv[i];
    q->ux[i] = ax * u1 + bx * u2;
    q->uy[i] = ay * u1 + by * u2;
    q->uo[i] = v->uv[i] - q->ux[i] * q0[0] - q->uy[i] * q0[1];
  }
  q->v = v;
  float z = v->params[2];
  q->kind = z >= 3 ? 3 : z > 1.5f ? 2 : z > .5f ? 1 : 0;
  if (q->kind && !p->tex) {
    return 0; /* GL samples texture 0: nothing the scene asks for */
  }
  q->r = v->params[0];
  float border = v->params[1];
  q->hole = 0;
  if (border > 0) {
    q->inner[0] = v->box[0] + border;
    q->inner[1] = v->box[1] + border;
    q->inner[2] = v->box[2] - 2 * border;
    q->inner[3] = v->box[3] - 2 * border;
    q->hole = q->inner[2] > 0 && q->inner[3] > 0;
    q->r2 = fmaxf(0, q->r - border);
  }
  q->sweep = v->params[3];
  if (q->sweep > 0) {
    q->cw = cosf(q->sweep);
    q->sw = sinf(q->sweep);
    q->ch = cosf(q->sweep * .5f);
    q->sh = sinf(q->sweep * .5f);
  }
  if (q->kind == 3) {
    q->k = (z - floorf(z)) * 32 - 1;
    const float *t = v->color;
    float a = fmaxf(t[3], .001f);
    for (int i = 0; i < 4; i++) {
      q->f[i] = t[i] / a;
    }
    if (z < 4) {
      float gray = q->f[0] * .25f + q->f[1] * .5f + q->f[2] * .25f;
      q->f[0] = q->f[1] = q->f[2] = q->f[3] = gray;
    }
  }
  return 1;
}

/* Whether texel columns and rows follow pixels one to one from X0, Y on: then TX, TY
 * is the texel of that pixel and the GPU's filter reads it alone. */
static int aligned(const Pass *p, const Quad *q, int x0, int x1, float yc, int *tx,
                   int *ty) {
  if (q->ux[1] != 0 || q->uy[0] != 0) {
    return 0;
  }
  float step_x = q->ux[0] * p->tw, step_y = (p->layer ? -q->uy[1] : q->uy[1]) * p->th;
  float u = (q->uo[0] + q->ux[0] * (x0 + .5f)) * p->tw - .5f;
  float v = q->uo[1] + q->uy[1] * yc;
  v = (p->layer ? 1 - v : v) * p->th - .5f;
  float cu = roundf(u), cv = roundf(v);
  if (fabsf(u - cu) > 1 / 512.f || fabsf(v - cv) > 1 / 512.f ||
      fabsf(step_x - 1) * (x1 - x0) > 1 / 512.f || fabsf(step_y - 1) > 1e-4f) {
    return 0;
  }
  *tx = (int)cu;
  *ty = (int)cv;
  return 1;
}

/* Pixels whose centre lies inside the quad on row centre YC: [*X0, *X1). */
static void row_span(const float *a, const float *b, float yc, int *x0, int *x1) {
  float lo = -INFINITY, hi = INFINITY;
  const float *k[2] = {a, b};
  for (int i = 0; i < 2; i++) {
    float base = k[i][0] + k[i][2] * yc, step = k[i][1];
    if (fabsf(step) < 1e-12f) {
      if (!(base >= 0 && base < 1)) {
        *x0 = *x1 = 0;
        return;
      }
      continue;
    }
    float t0 = -base / step, t1 = (1 - base) / step;
    if (t0 > t1) {
      float t = t0;
      t0 = t1;
      t1 = t;
    }
    lo = fmaxf(lo, t0);
    hi = fminf(hi, t1);
  }
  *x0 = lo > -1e9f ? (int)ceilf(lo - .5f) : -1000000000;
  *x1 = hi < 1e9f ? (int)ceilf(hi - .5f) : 1000000000;
}

static inline float snap(float v) {
  return roundf(v * 256) / 256;
}

static void draw_quad(Pass *p, const GpuVertex *v) {
  Quad q;
  if (!setup(p, v, &q)) {
    return;
  }
  const GpuVertex *v1 = v + 1, *v2 = v + 2;
  /* Corners in pixels, on the 1/256 pixel grid the rasterizer snaps them to. */
  float q0[2] = {snap(v->position[0] * p->sx), snap(v->position[1] * p->sy)};
  float q1[2] = {snap(v1->position[0] * p->sx), snap(v1->position[1] * p->sy)};
  float q2[2] = {snap(v2->position[0] * p->sx), snap(v2->position[1] * p->sy)};
  int upright = v->position[1] == v1->position[1] && v->position[0] == v2->position[0];
  /* Rows: the parallelogram's extent. Pixel centres on a top or left edge count. */
  float top = fminf(fminf(q0[1], q1[1]), fminf(q2[1], q1[1] + q2[1] - q0[1]));
  float bottom = fmaxf(fmaxf(q0[1], q1[1]), fmaxf(q2[1], q1[1] + q2[1] - q0[1]));
  int y0 = (int)ceilf(top - .5f), y1 = (int)ceilf(bottom - .5f);
  y0 = y0 < p->area[1] ? p->area[1] : y0;
  y1 = y1 > p->area[3] ? p->area[3] : y1;
  /* The quad's own parameters a and b in [0, 1): base + x * X + y * Y. */
  float e1[2] = {q1[0] - q0[0], q1[1] - q0[1]}, e2[2] = {q2[0] - q0[0], q2[1] - q0[1]};
  float det = e1[0] * e2[1] - e1[1] * e2[0];
  if (!det) {
    return;
  }
  float pa[3] = {0, e2[1] / det, -e2[0] / det}, pb[3] = {0, -e1[1] / det, e1[0] / det};
  pa[0] = -pa[1] * q0[0] - pa[2] * q0[1];
  pb[0] = -pb[1] * q0[0] - pb[2] * q0[1];
  int ux0 = (int)ceilf(fminf(q0[0], q1[0]) - .5f),
      ux1 = (int)ceilf(fmaxf(q0[0], q1[0]) - .5f);
  /* Upright and unmirrored: between the corners, coverage depends on the row alone. */
  int runs = upright && !p->simple && q.lx[0] > 0 && q.ly[1] > 0 && q.sweep <= 0;
  int mx0 = 0, mx1 = 0;
  const float *b = v->box;
  if (runs) {
    float margin = fmaxf(q.lx[0], q.ly[1]);
    float m0 = b[0] + q.r + margin, m1 = b[0] + b[2] - q.r - margin;
    if (q.hole) {
      m0 = fmaxf(m0, q.inner[0] + q.r2 + margin);
      m1 = fminf(m1, q.inner[0] + q.inner[2] - q.r2 - margin);
    }
    mx0 = (int)ceilf((m0 - q.lo[0]) / q.lx[0] - .5f);
    mx1 = (int)floorf((m1 - q.lo[0]) / q.lx[0] - .5f) + 1;
    if (mx1 < mx0) {
      mx1 = mx0;
    }
  }
  int opaque = q.kind == 0 && v->color[3] >= 1;
  uint32_t solid = pack(v->color[0], v->color[1], v->color[2], v->color[3]);
  for (int y = y0; y < y1; y++) {
    float yc = y + .5f;
    int x0, x1;
    if (upright) {
      x0 = ux0, x1 = ux1;
    } else {
      row_span(pa, pb, yc, &x0, &x1);
    }
    x0 = x0 < p->area[0] ? p->area[0] : x0;
    x1 = x1 > p->area[2] ? p->area[2] : x1;
    if (x0 >= x1) {
      continue;
    }
    uint32_t *row = p->px + (size_t)y * p->w;
    float row_cover = 1;
    int r0 = x0, r1 = x0; /* the run at ROW_COVER */
    if (p->simple) {
      r1 = x1;
    } else if (runs) {
      float ly = q.lo[1] + q.ly[1] * yc;
      row_cover = coverage(fabsf(ly - b[1] - b[3] * .5f) - b[3] * .5f, q.ly[1]);
      if (q.hole) {
        float d = fabsf(ly - q.inner[1] - q.inner[3] * .5f) - q.inner[3] * .5f;
        row_cover *= 1 - coverage(d, q.ly[1]);
      }
      r0 = mx0 > x0 ? mx0 : x0;
      r1 = mx1 < x1 ? mx1 : x1;
      if (r1 < r0) {
        r1 = r0;
      }
    }
    int fill0 = r0, fill1 = r1;
    if (q.kind == 0 && p->clip_count && r1 > r0) {
      clipped_run(p, yc, &fill0, &fill1, &x0, &x1);
    }
    if (q.kind == 0 && fill1 > fill0) {
      /* The middle of a solid run: one colour, one coverage. */
      if (opaque && row_cover >= 1) {
        for (int x = fill0; x < fill1; x++) {
          row[x] = solid;
        }
      } else if (row_cover > 0) {
        blend_solid(p, &q, row + fill0, fill1 - fill0, row_cover);
      }
    }
    int tx = 0, ty = 0, direct = q.kind && aligned(p, &q, x0, x1, yc, &tx, &ty);
    if (direct && q.kind == 3 && !p->layer && p->tbytes == 4) {
      text_table(p, &q);
    }
    int clip = p->clip_count > 0;
    /* A picture in its own colours, texel for pixel: where it is opaque or empty and
     * fully covered, the GPU leaves the texel or the pixel exactly. */
    const float *tint = v->color;
    const unsigned char *pictures =
        direct && q.kind == 1 && !p->layer && p->tbytes == 4 && ty >= 0 && ty < p->th &&
                tint[0] == 1 && tint[1] == 1 && tint[2] == 1 && tint[3] == 1
            ? p->tex + (size_t)ty * p->tw * 4
            : NULL;
    for (int x = x0; x < x1; x++) {
      if (q.kind == 0 && x >= fill0 && x < fill1) {
        x = fill1 - 1;
        continue;
      }
      float xc = x + .5f;
      float cover = x >= r0 && x < r1 ? row_cover : shape_cover(p, &q, x, y);
      if (cover <= 0) {
        continue;
      }
      if (clip) {
        cover *= clip_cover(p, xc, yc);
        if (cover <= 0) {
          continue;
        }
      }
      int ix = tx + (x - x0);
      if (pictures && cover >= 1 && ix >= 0 && ix < p->tw) {
        const unsigned char *t = pictures + (size_t)ix * 4;
        if (t[3] == 255) {
          row[x] = 0xff000000u | (uint32_t)t[0] << 16 | (uint32_t)t[1] << 8 | t[2];
          continue;
        }
        if (!(t[0] | t[1] | t[2] | t[3])) {
          continue;
        }
      }
      if (!q.kind) {
        fragment(p, &q, row + x, cover, NULL, NULL);
        continue;
      }
      float s[4], m[4];
      const float *table = NULL;
      if (direct) {
        if (q.kind == 3 && p->lut_ready && !p->layer && p->tbytes == 4 && ix >= 0 &&
            ix < p->tw && ty >= 0 && ty < p->th) {
          const unsigned char *t = p->tex + ((size_t)ty * p->tw + ix) * 4;
          if (!(t[0] | t[1] | t[2] | t[3])) {
            continue;
          }
          for (int i = 0; i < 4; i++) {
            m[i] = p->lut[i][t[i]];
          }
          table = m;
          s[0] = s[1] = s[2] = s[3] = 0;
        } else {
          texel(p, ix, ty, s);
        }
      } else {
        sample(p, q.uo[0] + q.ux[0] * xc + q.uy[0] * yc,
               q.uo[1] + q.ux[1] * xc + q.uy[1] * yc, s);
      }
      if (q.kind == 2 && s[0] <= 0) {
        continue;
      }
      fragment(p, &q, row + x, cover, s, table);
    }
  }
}

/* ---- Damage (renderer.c's changes and remember) -----------------------------------
 */

static int by_key(const void *a, const void *b) {
  const Key *x = a, *y = b;
  if (x->key != y->key) {
    return x->key < y->key ? -1 : 1;
  }
  return x->index < y->index ? -1 : x->index > y->index;
}

static void include(float *area, const float *bounds) {
  area[0] = fminf(area[0], bounds[0]);
  area[1] = fminf(area[1], bounds[1]);
  area[2] = fmaxf(area[2], bounds[2]);
  area[3] = fmaxf(area[3], bounds[3]);
}

static int changes(GpuRaster *r, const GpuScene *s, int w, int h, float *area) {
  area[0] = area[1] = INFINITY;
  area[2] = area[3] = -INFINITY;
  float span[2];
  gpu_scene_span(s, span);
  if (!r->previous_valid || r->previous_w != w || r->previous_h != h ||
      memcmp(r->previous_span, span, sizeof span) ||
      memcmp(r->previous_gamma, s->capture.text_gamma, sizeof r->previous_gamma) ||
      memcmp(r->previous_background, s->background, sizeof s->background)) {
    return 0;
  }
  size_t n = s->vertex_count / 6, m = r->previous_count;
  size_t need_keys = n + m ? n + m : 1, need_match = n ? n : 1;
  if (need_keys > r->keys_capacity) {
    Key *grown = realloc(r->keys, need_keys * sizeof *grown);
    if (!grown) {
      return 0;
    }
    r->keys = grown;
    r->keys_capacity = need_keys;
  }
  if (need_match > r->match_capacity) {
    size_t *grown = realloc(r->match, need_match * sizeof *grown);
    if (!grown) {
      return 0;
    }
    r->match = grown;
    r->match_capacity = need_match;
  }
  Key *now = r->keys, *before = r->keys + n;
  size_t *match = r->match;
  for (size_t i = 0; i < n; i++) {
    now[i] = (Key){s->quads[i].key, i};
  }
  for (size_t i = 0; i < m; i++) {
    before[i] = (Key){r->previous[i].key, i};
  }
  qsort(now, n, sizeof *now, by_key);
  qsort(before, m, sizeof *before, by_key);
  size_t i = 0, j = 0;
  while (i < n || j < m) {
    if (j == m || (i < n && now[i].key < before[j].key)) {
      match[now[i].index] = SIZE_MAX;
      include(area, s->quads[now[i++].index].bounds);
    } else if (i == n || before[j].key < now[i].key) {
      include(area, r->previous[before[j++].index].bounds);
    } else {
      match[now[i++].index] = before[j++].index;
    }
  }
  size_t latest = 0;
  int seen = 0;
  for (i = 0; i < n; i++) {
    if (match[i] == SIZE_MAX) {
      continue;
    }
    if (seen && match[i] < latest) {
      include(area, s->quads[i].bounds);
    } else {
      latest = match[i];
      seen = 1;
    }
  }
  return 1;
}

static int remember(GpuRaster *r, const GpuScene *s, int w, int h) {
  size_t n = s->vertex_count / 6;
  if (n > r->previous_capacity) {
    GpuQuad *grown = realloc(r->previous, n * sizeof *grown);
    if (!grown) {
      r->previous_valid = 0;
      return 0;
    }
    r->previous = grown;
    r->previous_capacity = n;
  }
  if (n) {
    memcpy(r->previous, s->quads, n * sizeof *s->quads);
  }
  r->previous_count = n;
  r->previous_w = w;
  r->previous_h = h;
  memcpy(r->previous_background, s->background, sizeof s->background);
  gpu_scene_span(s, r->previous_span);
  memcpy(r->previous_gamma, s->capture.text_gamma, sizeof r->previous_gamma);
  r->previous_valid = 1;
  return 1;
}

/* AREA in layout units to pixels, one more on each side: left, top, right, bottom. */
static void physical(const float *area, float sx, float sy, int w, int h, int *out) {
  memset(out, 0, 4 * sizeof *out);
  if (!(area[2] > area[0] && area[3] > area[1])) {
    return;
  }
  int x0 = (int)fmaxf(0, floorf(area[0] * sx) - 1);
  int y0 = (int)fmaxf(0, floorf(area[1] * sy) - 1);
  int x1 = (int)fminf(w, ceilf(area[2] * sx) + 1);
  int y1 = (int)fminf(h, ceilf(area[3] * sy) + 1);
  if (x1 > x0 && y1 > y0) {
    out[0] = x0;
    out[1] = y0;
    out[2] = x1;
    out[3] = y1;
  }
}

static int touches(const float *a, const float *b) {
  return a[0] < b[2] && b[0] < a[2] && a[1] < b[3] && b[1] < a[3];
}

static void fill(uint32_t *px, int stride, const int *rect, uint32_t value) {
  for (int y = rect[1]; y < rect[3]; y++) {
    uint32_t *row = px + (size_t)y * stride;
    for (int x = rect[0]; x < rect[2]; x++) {
      row[x] = value;
    }
  }
}

/* ---- The API
 * ------------------------------------------------------------------------- */

GpuRaster *gpu_raster_create(char *error, size_t capacity) {
  GpuRaster *r = calloc(1, sizeof *r);
  if (!r) {
    if (capacity) {
      snprintf(error, capacity, "CPU renderer allocation failed");
    }
    return NULL;
  }
  if (capacity) {
    error[0] = 0;
  }
  return r;
}

void gpu_raster_viewport(GpuRaster *r, int w, int h) {
  if (!r) {
    return;
  }
  if (w < 0 || h < 0 || (!w != !h)) {
    fail(r, "invalid output viewport");
    return;
  }
  if (r->output_w != w || r->output_h != h) {
    r->output_w = w;
    r->output_h = h;
    r->drawn_id = 0;
  }
}

void gpu_raster_forget(GpuRaster *r) {
  if (r) {
    r->drawn_id = 0;
    r->previous_valid = 0;
  }
}

const uint32_t *gpu_raster_pixels(const GpuRaster *r, int *w, int *h) {
  if (!r || !r->frame) {
    return NULL;
  }
  *w = r->frame_w;
  *h = r->frame_h;
  return r->frame;
}

int gpu_raster_damage(const GpuRaster *r, int rect[4]) {
  if (!r || !r->damaged) {
    return 0;
  }
  rect[0] = r->damage[0];
  rect[1] = r->damage[1];
  rect[2] = r->damage[2] - r->damage[0];
  rect[3] = r->damage[3] - r->damage[1];
  return 1;
}

const char *gpu_raster_error(const GpuRaster *r) {
  return r ? r->error : "renderer is NULL";
}

void gpu_raster_trim(GpuRaster *r) {
  for (int i = 0; r && i < GPU_MAX_GROUPS; i++) {
    free(r->layers[i].pixels);
    r->layers[i] = (Layer){0};
  }
}

void gpu_raster_destroy(GpuRaster *r) {
  if (!r) {
    return;
  }
  gpu_raster_trim(r);
  free(r->frame);
  free(r->previous);
  free(r->keys);
  free(r->match);
  free(r);
}

static Layer *layer(GpuRaster *r, int depth, int w, int h) {
  Layer *l = &r->layers[depth];
  if (l->w != w || l->h != h) {
    free(l->pixels);
    l->pixels = calloc((size_t)w * h, sizeof *l->pixels);
    l->w = l->pixels ? w : 0;
    l->h = l->pixels ? h : 0;
  }
  return l->pixels ? l : NULL;
}

int gpu_raster_draw(GpuRaster *r, const GpuScene *s, int force) {
  if (!r || !s) {
    return -1;
  }
  if (r->drawn_id && r->drawn_id == s->id && !force) {
    return 0;
  }
  r->error[0] = 0;
  r->drawn_id = 0;
  const GpuCapture *capture = &s->capture;
  int sized = capture->output_width > 0 && capture->output_height > 0;
  int w = r->output_w ? r->output_w : sized ? capture->output_width : s->width;
  int h = r->output_h ? r->output_h : sized ? capture->output_height : s->height;
  if (w <= 0 || h <= 0 || (size_t)w > SIZE_MAX / 4 / (size_t)h) {
    return fail(r, "invalid CPU frame size");
  }
  if (r->frame_w != w || r->frame_h != h) {
    free(r->frame);
    r->frame = malloc((size_t)w * h * sizeof *r->frame);
    r->frame_w = r->frame ? w : 0;
    r->frame_h = r->frame ? h : 0;
    r->previous_valid = 0;
    if (!r->frame) {
      return fail(r, "CPU frame allocation failed");
    }
  }
  float span[2];
  gpu_scene_span(s, span);
  float sx = w / span[0], sy = h / span[1];
  float changed[4], repair[4];
  /* A stretched box shows its contents elsewhere than they were drawn. */
  int partial = !force && !s->stretched && changes(r, s, w, h, changed);
  if (!partial) {
    changed[0] = changed[1] = 0;
    changed[2] = span[0];
    changed[3] = span[1];
  }
  memcpy(repair, changed, sizeof repair);
  r->damaged = partial;
  physical(changed, sx, sy, w, h, r->damage);
  if (partial && !(repair[2] > repair[0] && repair[3] > repair[1])) {
    if (!remember(r, s, w, h)) {
      return fail(r, "CPU damage state allocation failed");
    }
    r->drawn_id = s->id;
    return 0;
  }
  int scissor[4] = {0, 0, w, h};
  if (partial) {
    physical(repair, sx, sy, w, h, scissor);
    repair[0] = scissor[0] / sx;
    repair[1] = scissor[1] / sy;
    repair[2] = scissor[2] / sx;
    repair[3] = scissor[3] / sy;
  }
  const float *bg = s->background;
  fill(r->frame, w, scissor, pack(bg[0], bg[1], bg[2], bg[3]));
  Pass p = {.w = w, .h = h, .sx = sx, .sy = sy, .gamma = s->capture.text_gamma};
  uint32_t *targets[GPU_MAX_GROUPS + 1] = {r->frame};
  int depth = 0;
  for (size_t i = 0; i < s->batch_count; i++) {
    const GpuBatch *b = &s->batches[i];
    if (b->kind == GPU_GROUP_BEGIN) {
      if (partial && !touches(b->bounds, repair)) {
        i = (size_t)b->end;
        continue;
      }
      if (depth == GPU_MAX_GROUPS) {
        return fail(r, "CPU group limit exceeded");
      }
      Layer *l = layer(r, depth, w, h);
      if (!l) {
        return fail(r, "CPU layer allocation failed");
      }
      targets[++depth] = l->pixels;
      float area[4] = {b->bounds[0], b->bounds[1], b->bounds[2], b->bounds[3]};
      if (partial) {
        area[0] = fmaxf(area[0], repair[0]);
        area[1] = fmaxf(area[1], repair[1]);
        area[2] = fminf(area[2], repair[2]);
        area[3] = fminf(area[3], repair[3]);
      }
      int rect[4];
      physical(area, sx, sy, w, h, rect);
      fill(l->pixels, w, rect, 0);
      continue;
    }
    if (partial && b->kind != GPU_GROUP_END && !touches(b->extent, repair)) {
      continue;
    }
    p.tex = NULL;
    p.layer = 0;
    if (b->kind == GPU_GROUP_END) {
      if (!depth) {
        return fail(r, "CPU group mismatch");
      }
      if (b->effect && b->count) {
        const float *box = s->vertices[b->first].box;
        float held[4] = {box[0], box[1], box[0] + box[2], box[1] + box[3]};
        int rect[4];
        physical(held, sx, sy, w, h, rect);
        if (!effect_apply(targets[depth], targets[depth - 1], w, rect, b->effect,
                          b->sigma * sx, b->shift[0] * sx, b->shift[1] * sy)) {
          return fail(r, "CPU effect allocation failed");
        }
      }
      p.tex = (const unsigned char *)targets[depth--];
      p.layer = 1;
      p.tw = w;
      p.th = h;
      p.tbytes = 4;
    } else if (b->kind == GPU_THREE) {
      return fail(r, "Three views need the GPU renderer");
    } else if (b->texture >= 0) {
      const GpuTexture *t = &s->textures[b->texture];
      if (t->image && t->image->fragment) {
        return fail(r, "Fragment shaders need the GPU renderer");
      }
      p.tex = t->image ? t->image->pixels : t->pixels;
      p.tw = t->width;
      p.th = t->height;
      p.tbytes = (int)gpu_pixel_bytes(t->mask);
      if (!p.tex || p.tw <= 0 || p.th <= 0) {
        return fail(r, "invalid scene texture");
      }
    }
    if (!b->count) {
      continue;
    }
    Clipping settled;
    settle_clips(s, b, sx, sy, w, h, &settled);
    int area[4] = {0, 0, w, h};
    if (settled.cut) {
      memcpy(area, settled.area, sizeof area);
    }
    p.area[0] = area[0] > scissor[0] ? area[0] : scissor[0];
    p.area[1] = area[1] > scissor[1] ? area[1] : scissor[1];
    p.area[2] = area[2] < scissor[2] ? area[2] : scissor[2];
    p.area[3] = area[3] < scissor[3] ? area[3] : scissor[3];
    if (p.area[2] <= p.area[0] || p.area[3] <= p.area[1]) {
      continue;
    }
    p.px = targets[depth];
    p.simple = settled.plain;
    p.clip_count = settled.plain ? 0 : settled.count;
    for (int c = 0; c < p.clip_count; c++) {
      p.clips[c] = &b->clips[settled.keep[c]];
    }
    for (int v = b->first; v + 6 <= b->first + b->count; v += 6) {
      draw_quad(&p, &s->vertices[v]);
    }
  }
  if (depth) {
    return fail(r, "CPU group unclosed");
  }
  if (!remember(r, s, w, h)) {
    return fail(r, "CPU damage state allocation failed");
  }
  r->drawn_id = s->id;
  return 1;
}
