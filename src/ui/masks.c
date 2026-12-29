#include "masks.h"
#include "../app.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* One rasterizer for the rounded shapes and blurred box shadows of every host. */

/* Pixel span of a clip shape on one pixel row, sampled at the row's pixel
 * centers and clamped to [x0, x1). Solid fills use it to cut rounded
 * corners and circles without antialiasing. */
int ui_shape_row(const AppShape *shape, int y, int x0, int x1, int *span_x,
                 int *span_w) {
  if (!shape->kind || shape->w <= 0 || shape->h <= 0 || x1 <= x0) {
    return 0;
  }
  double py = y + 0.5;
  if (py < shape->y || py >= shape->y + shape->h) {
    return 0;
  }
  double left = shape->x, right = shape->x + shape->w;
  if (shape->kind == APP_SHAPE_CIRCLE) {
    double cy = shape->y + shape->h / 2.0;
    double dy = (py - cy) / (shape->h / 2.0);
    double inner = 1 - dy * dy;
    if (inner < 0) {
      return 0;
    }
    double half = shape->w / 2.0 * sqrt(inner);
    left = shape->x + shape->w / 2.0 - half;
    right = shape->x + shape->w / 2.0 + half;
  } else if (shape->kind == APP_SHAPE_ROUND) {
    int r = shape->radius;
    if (2 * r > shape->w) {
      r = shape->w / 2;
    }
    if (2 * r > shape->h) {
      r = shape->h / 2;
    }
    if (r > 0) {
      double dy;
      if (py < shape->y + r) {
        dy = shape->y + r - py;
      } else if (py > shape->y + shape->h - r) {
        dy = py - (shape->y + shape->h - r);
      } else {
        dy = 0;
      }
      if (dy >= r) {
        return 0;
      }
      double cut = r - sqrt(r * (double)r - dy * dy);
      left += cut;
      right -= cut;
    }
  } else if (shape->kind == APP_SHAPE_CORNERS) {
    for (int i = 0; i < 4; i++) {
      double rx = shape->corners[2 * i], ry = shape->corners[2 * i + 1];
      double depth = i < 2 ? py - shape->y : shape->y + shape->h - py;
      if (depth < ry) {
        double t = 1 - depth / ry;
        double cut = rx * (1 - sqrt(1 - t * t));
        if (i == 0 || i == 3) {
          left = fmax(left, shape->x + cut);
        } else {
          right = fmin(right, shape->x + shape->w - cut);
        }
      }
    }
  } else {
    return 0;
  }
  int start = x0 > (int)floor(left - 0.5) ? x0 : (int)floor(left - 0.5);
  int end = x1 < (int)ceil(right + 0.5) ? x1 : (int)ceil(right + 0.5);
  while (start < end && !app_shape_contains(shape, start + 0.5f, (float)py)) {
    start++;
  }
  while (end > start && !app_shape_contains(shape, end - 1 + 0.5f, (float)py)) {
    end--;
  }
  if (end <= start) {
    return 0;
  }
  *span_x = start;
  *span_w = end - start;
  return 1;
}

float ui_mask_coverage(float x, float y, float w, float h, const float radius[8]) {
  float across = fminf(x + 1, w) - fmaxf(x, 0);
  float down = fminf(y + 1, h) - fmaxf(y, 0);
  if (!(across > 0 && down > 0)) {
    return 0;
  }
  float cover = across * down;
  x += .5f;
  y += .5f;
  for (int i = 0; i < 4; i++) {
    float rx = radius[2 * i], ry = radius[2 * i + 1];
    float dx = i == 0 || i == 3 ? rx - x : x - (w - rx);
    float dy = i < 2 ? ry - y : y - (h - ry);
    if (dx > 0 && dy > 0 && rx > 0 && ry > 0) {
      /* How far the middle of the pixel lies outside the ellipse of the corner. */
      float u = dx / rx, v = dy / ry, away = sqrtf(u * u + v * v);
      float slope = sqrtf(u * u / (rx * rx) + v * v / (ry * ry));
      cover = fminf(cover, fmaxf(0, .5f - away * (away - 1) / slope));
    }
  }
  return cover;
}

/* N / D for N up to 256 * D. Phones without a division instruction need this. */
static unsigned divide(unsigned n, unsigned d, unsigned inverse) {
  return inverse ? (unsigned)((uint64_t)n * inverse >> 32) : n / d;
}

/* Only COUNT pixels of a symmetric line are there: read the twin of the others. */
static int twin(int at, int extent, int count) {
  return at < count ? at : extent - 1 - at;
}

/* COLUMNS and ROWS are all, or the first half where the other one mirrors it. */
static void blur(const unsigned char *in, unsigned char *out, int w, int h, int columns,
                 int rows, int radius, int vertical) {
  enum { BAND = 256 };

  unsigned diameter = 2 * radius + 1, half = diameter / 2;
  unsigned inverse =
      diameter > 1 && diameter < 4096 ? (unsigned)((1ull << 32) / diameter) + 1 : 0;
  if (!vertical) {
    for (int y = 0; y < rows; y++, in += w, out += w) {
      if (y && !memcmp(in, in - w, columns)) {
        memcpy(out, out - w, columns);
        continue;
      }
      unsigned sum = 0;
      for (int x = 0; x <= radius && x < columns; x++) {
        sum += in[x];
      }
      for (int x = 0; x < columns; x++) {
        out[x] = (unsigned char)divide(sum + half, diameter, inverse);
        if (x >= radius) {
          sum -= in[x - radius];
        }
        if (x + radius + 1 < w) {
          sum += in[twin(x + radius + 1, w, columns)];
        }
      }
    }
    return;
  }
  /* Row by row, as the memory lies, for a band of columns at a time. */
  for (int left = 0; left < columns; left += BAND) {
    unsigned sum[BAND] = {0};
    int band = columns - left < BAND ? columns - left : BAND;
    for (int y = 0; y <= radius && y < rows; y++) {
      for (int x = 0; x < band; x++) {
        sum[x] += in[(size_t)y * w + left + x];
      }
    }
    for (int y = 0; y < rows; y++) {
      unsigned char *to = out + (size_t)y * w + left;
      int next = y + radius + 1;
      const unsigned char *leave =
          y >= radius ? in + (size_t)(y - radius) * w + left : NULL;
      const unsigned char *enter =
          next < h ? in + (size_t)twin(next, h, rows) * w + left : NULL;
      for (int x = 0; x < band; x++) {
        to[x] = (unsigned char)divide(sum[x] + half, diameter, inverse);
        sum[x] += (enter ? enter[x] : 0) - (leave ? leave[x] : 0);
      }
    }
  }
}

void ui_mask_blur(const unsigned char *in, unsigned char *out, int w, int h, int radius,
                  int vertical) {
  blur(in, out, w, h, w, h, radius, vertical);
}

unsigned char *ui_mask_shape(int width, int height, int radius, int border,
                             float scale) {
  int w = (int)lroundf((float)width * scale), h = (int)lroundf((float)height * scale);
  float line = (float)border * scale, outer[8], inner[8];
  for (int i = 0; i < 8; i++) {
    outer[i] = fminf((float)radius * scale, fminf((float)w, (float)h) / 2);
    inner[i] = fmaxf(0, outer[i] - line);
  }
  unsigned char *alpha = malloc((size_t)w * (size_t)h);
  for (int y = 0; alpha && y < h; y++) {
    for (int x = 0; x < w; x++) {
      float cover = ui_mask_coverage((float)x, (float)y, (float)w, (float)h, outer);
      if (border) {
        cover -= ui_mask_coverage((float)x - line, (float)y - line, (float)w - 2 * line,
                                  (float)h - 2 * line, inner);
      }
      alpha[(size_t)y * w + x] = (unsigned char)(fmaxf(0, cover) * 255 + .5f);
    }
  }
  return alpha;
}

UiMaskBox ui_mask_box(const AppRect *r) {
  const CssBorderPaint *css = &r->css_box;
  UiMaskBox box = {.w = r->w, .h = r->h};
  box.opaque = !r->appearance.kind && style_background_alpha(r->color) == 255;
  for (int i = 0; i < 4; i++) {
    float most = fminf((float)r->w, (float)r->h) / 2;
    box.radius[2 * i] = css->active ? css->radius[2 * i] : fminf(r->radius, most);
    box.radius[2 * i + 1] =
        css->active ? css->radius[2 * i + 1] : fminf(r->radius, most);
    if (css->active && (css->shape[i] != 1 || css->background.clip[i] != 0)) {
      box.opaque = 0;
    }
  }
  return box;
}

/* A see-through element doesn't show its own shadow. Only its corners need individual
   coverage values. */
static void remove_interior(unsigned char *alpha, int width, int height, int w, int h,
                            const float radius[8], int left, int top) {
  int first = left < 0 ? -left : 0;
  int last = w < width - left ? w : width - left;
  if (first >= last) {
    return;
  }
  float rx = 0, ry = 0;
  for (int i = 0; i < 4; i++) {
    rx = fmaxf(rx, radius[2 * i]);
    ry = fmaxf(ry, radius[2 * i + 1]);
  }
  int across = (int)ceilf(rx), down = (int)ceilf(ry);
  for (int y = 0; y < h; y++) {
    int py = top + y;
    if (py < 0 || py >= height) {
      continue;
    }
    unsigned char *row = alpha + (size_t)py * width;
    int inset = y < down || y >= h - down ? across : 0;
    int end = w - inset < last ? w - inset : last;
    for (int x = first; x < last; x++) {
      unsigned char *at = &row[left + x];
      if (x >= inset && x < end) {
        memset(at, 0, end - x);
        x = end - 1;
        continue;
      }
      float cover = ui_mask_coverage((float)x, (float)y, (float)w, (float)h, radius);
      *at = (unsigned char)((float)*at * (1 - cover) + .5f);
    }
  }
}

static void expand_center(unsigned char *alpha, int width, int height, int full_width,
                          int full_height) {
  /* Expand in place from the end so the next source row stays intact. */
  int left = width / 2, top = height / 2;
  for (int y = full_height - 1; y >= 0; y--) {
    int row = y < top ? y : y - (full_height - height);
    if (y >= top && row < top) {
      row = top;
    }
    unsigned char *src = alpha + (size_t)row * width;
    unsigned char *dst = alpha + (size_t)y * full_width;
    unsigned char center = src[left];
    memmove(dst + left + (full_width - width), src + left, width - left);
    memmove(dst, src, left);
    memset(dst + left, center, full_width - width);
  }
}

/* The radii of the three box blurs that together come closest to a Gaussian blur of
   SIGMA. A blur of radius R adds R * (R + 1) / 3 to the variance. */
static int blur_passes(float sigma, int radius[3]) {
  int least = (int)((sqrtf(1 + 4 * sigma * sigma) - 1) / 2);
  float missing = 3 * (sigma * sigma - (float)(least * (least + 1)));
  int wider = (int)lroundf(missing / (float)(2 * (least + 1)));
  for (int i = 0; i < 3; i++) {
    radius[i] = least + (i < wider);
  }
  return radius[0] + radius[1] + radius[2];
}

typedef struct {
  UiShadowFrame frame;
  int w, h, pad, passes[3]; /* the box in the picture, the space around it, the blur */
  float spread, inner[8], outer[8];
} Shadow;

/* The blur reaches no further than the padding. Beyond the corners, spread and offset,
   the center rows and columns are identical, even after removing the element. */
static Shadow shadow_measure(const UiMaskBox *box, const BoxShadow *s, float scale) {
  Shadow m = {.spread = (float)s->spread * scale};
  int w = (int)lroundf((float)box->w * scale), h = (int)lroundf((float)box->h * scale);
  int dx = (int)lroundf((float)s->x * scale), dy = (int)lroundf((float)s->y * scale);
  int reach = blur_passes((float)s->blur * scale / 2, m.passes);
  m.pad = reach + (int)ceilf(fabsf(m.spread)) + 2;
  float widest = 0;
  for (int i = 0; i < 8; i++) {
    m.inner[i] = box->radius[i] * scale;
    m.outer[i] = css_shadow_radius(m.inner[i], m.spread);
    widest = fmaxf(widest, m.inner[i]);
  }
  int edge = (int)ceilf(widest) + m.pad;
  int core_w = 2 * (edge + abs(dx)) + 1, core_h = 2 * (edge + abs(dy)) + 1;
  m.w = w < core_w ? w : core_w;
  m.h = h < core_h ? h : core_h;
  int left = m.pad - dx, top = m.pad - dy;
  m.frame = (UiShadowFrame){.w = m.w + 2 * m.pad,
                            .h = m.h + 2 * m.pad,
                            .across = w - m.w,
                            .down = h - m.h,
                            .box = {left, top, left + w, top + h}};
  return m;
}

static int shadow_fits(int w, int h) {
  return w > 0 && h > 0 && (size_t)w * (size_t)h <= 8u * 1024u * 1024u;
}

/* The picture of a shadow in a buffer with room for ROOM bytes. */
static unsigned char *shadow_fill(const Shadow *m, int opaque, size_t room) {
  const float *outer = m->outer;
  const int width = m->frame.w, height = m->frame.h;
  unsigned char *alpha = malloc(room);
  unsigned char *scratch = malloc((size_t)width * (size_t)height);
  if (!alpha || !scratch) {
    free(alpha);
    free(scratch);
    return NULL;
  }
  /* Every blur pass preserves the mirror axes between equal corners. The padding
     exceeds the filter radius, even on a one-pixel element. */
  size_t pair = 2 * sizeof *outer;
  int across = !memcmp(outer, outer + 2, pair) && !memcmp(outer + 4, outer + 6, pair);
  int down = !memcmp(outer, outer + 6, pair) && !memcmp(outer + 2, outer + 4, pair);
  int columns = across ? (width + 1) / 2 : width;
  int rows = down ? (height + 1) / 2 : height;
  float box_w = (float)m->w + 2 * m->spread, box_h = (float)m->h + 2 * m->spread;
  float left = fmaxf(outer[0], outer[6]), right = box_w - fmaxf(outer[2], outer[4]);
  float top = fmaxf(outer[1], outer[3]), bottom = box_h - fmaxf(outer[5], outer[7]);
  for (int y = 0; y < rows; y++) {
    unsigned char *row = alpha + (size_t)y * width;
    float at_y = (float)(y - m->pad) + m->spread;
    /* Between the corners, each row and each column equals the one before it. */
    if (y && at_y - 1 >= top && at_y + 1 <= bottom) {
      memcpy(row, row - width, columns);
      continue;
    }
    for (int x = 0; x < columns; x++) {
      float at_x = (float)(x - m->pad) + m->spread;
      if (x && at_x - 1 >= left && at_x + 1 <= right) {
        row[x] = row[x - 1];
        continue;
      }
      row[x] = (unsigned char)(ui_mask_coverage(at_x, at_y, box_w, box_h, outer) * 255 +
                               .5f);
    }
  }
  for (int i = 0; i < 3 && m->passes[i]; i++) {
    blur(alpha, scratch, width, height, columns, rows, m->passes[i], 0);
    blur(scratch, alpha, width, height, columns, rows, m->passes[i], 1);
  }
  for (int y = 0; y < rows; y++) {
    unsigned char *row = alpha + (size_t)y * width;
    for (int x = columns; x < width; x++) {
      row[x] = row[width - 1 - x];
    }
  }
  for (int y = rows; y < height; y++) {
    memcpy(alpha + (size_t)y * width, alpha + (size_t)(height - 1 - y) * width, width);
  }
  free(scratch);
  if (!opaque) {
    remove_interior(alpha, width, height, m->w, m->h, m->inner, m->frame.box[0],
                    m->frame.box[1]);
  }
  return alpha;
}

UiShadowFrame ui_shadow_frame(const UiMaskBox *box, const BoxShadow *s, float scale) {
  return shadow_measure(box, s, scale).frame;
}

unsigned char *ui_shadow_pixels(const UiMaskBox *box, const BoxShadow *s, float scale) {
  Shadow m = shadow_measure(box, s, scale);
  return shadow_fits(m.frame.w, m.frame.h)
             ? shadow_fill(&m, box->opaque, (size_t)m.frame.w * (size_t)m.frame.h)
             : NULL;
}

unsigned char *ui_mask_shadow(const UiMaskBox *box, const BoxShadow *s, float scale,
                              int *mw, int *mh) {
  Shadow m = shadow_measure(box, s, scale);
  *mw = m.frame.w + m.frame.across;
  *mh = m.frame.h + m.frame.down;
  unsigned char *alpha = shadow_fits(*mw, *mh)
                             ? shadow_fill(&m, box->opaque, (size_t)*mw * (size_t)*mh)
                             : NULL;
  if (alpha && (m.frame.across || m.frame.down)) {
    expand_center(alpha, m.frame.w, m.frame.h, *mw, *mh);
  }
  return alpha;
}
