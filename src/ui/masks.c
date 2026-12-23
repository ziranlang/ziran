#include "masks.h"
#include "../app.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* One rasterizer for the UI core's rounded coverage masks and blurred box
   shadows: love paints them as textures, the X11 host uploads them as A8
   pixmaps and the Android host draws them as bitmaps. The hosts sample at
   different densities, so each keeps its exact current pixels. */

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

float ui_mask_coverage(float x, float y, float w, float h, float r,
                       UiMaskSamples samples) {
  /* Only a fractional edge or a corner needs the sample grid. */
  if (x <= -1 || y <= -1 || x >= w || y >= h) {
    return 0;
  }
  if (x >= 0 && y >= 0 && x + 1 <= w && y + 1 <= h &&
      ((x >= r && x + 1 <= w - r) || (y >= r && y + 1 <= h - r))) {
    return 1;
  }
  if (r > w / 2) {
    r = w / 2;
  }
  if (r > h / 2) {
    r = h / 2;
  }
  int per_side = samples == UI_MASK_SAMPLES_4 ? 2 : 4;
  int inside = 0;
  for (int sy = 0; sy < per_side; sy++) {
    for (int sx = 0; sx < per_side; sx++) {
      float px = x + (sx + 0.5f) / per_side, py = y + (sy + 0.5f) / per_side;
      if (px < 0 || py < 0 || px >= w || py >= h) {
        continue;
      }
      float dx = px < r ? r - px : px > w - r ? px - (w - r) : 0;
      float dy = py < r ? r - py : py > h - r ? py - (h - r) : 0;
      inside += dx * dx + dy * dy <= r * r;
    }
  }
  return (float)inside / (float)(per_side * per_side);
}

/* N / D for N up to 256 * D. Phones without a division instruction need this. */
static unsigned divide(unsigned n, unsigned d, unsigned inverse) {
  return inverse ? (unsigned)((uint64_t)n * inverse >> 32) : n / d;
}

/* The mirrored half of a symmetric line isn't there: read its twin. */
static int twin(int at, int extent, int count) {
  return at < count ? at : extent - 1 - at;
}

static void blur(const unsigned char *in, unsigned char *out, int w, int h, int radius,
                 int vertical, int symmetric) {
  enum { BAND = 256 };

  int columns = symmetric ? (w + 1) / 2 : w, rows = symmetric ? (h + 1) / 2 : h;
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
  blur(in, out, w, h, radius, vertical, 0);
}

static unsigned char *shape(int w, int h, float radius, float line,
                            UiMaskSamples samples) {
  unsigned char *alpha = malloc((size_t)w * (size_t)h);
  if (!alpha) {
    return NULL;
  }
  float inner_radius = radius - line > 0 ? radius - line : 0;
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      float cover = ui_mask_coverage((float)x, (float)y, (float)w, (float)h,
                                     (float)radius, samples);
      if (line) {
        cover -= ui_mask_coverage((float)x - line, (float)y - line, (float)w - 2 * line,
                                  (float)h - 2 * line, inner_radius, samples);
        cover = cover < 0 ? 0 : cover;
      }
      alpha[(size_t)y * (size_t)w + (size_t)x] = (unsigned char)(cover * 255 + 0.5f);
    }
  }
  return alpha;
}

unsigned char *ui_mask_shape(int w, int h, int radius, int line,
                             UiMaskSamples samples) {
  return shape(w, h, (float)radius, (float)line, samples);
}

unsigned char *ui_mask_shape_scaled(int w, int h, int radius, int line, float scale,
                                    UiMaskSamples samples) {
  return shape((int)lroundf((float)w * scale), (int)lroundf((float)h * scale),
               (float)radius * scale, (float)line * scale, samples);
}

int ui_mask_shadow_pad(int blur, int spread) {
  /* Three box passes approximate CSS's Gaussian blur of two sigma. */
  int box_radius = (int)ceilf((float)blur * .5f);
  return 3 * box_radius + abs(spread) + 2;
}

/* Outer box shadows never cover the inside of a transparent element. Only
   the four corners need individual coverage values. */
static void remove_interior(unsigned char *alpha, int width, int height, int w, int h,
                            float radius, int left, int top, UiMaskSamples samples) {
  int first = left < 0 ? -left : 0;
  int last = w < width - left ? w : width - left;
  if (first >= last) {
    return;
  }
  int corner = (int)ceilf(fmaxf(0, fminf(radius, fminf(w, h) / 2)));
  for (int y = 0; y < h; y++) {
    int py = top + y;
    if (py < 0 || py >= height) {
      continue;
    }
    unsigned char *row = alpha + (size_t)py * width;
    int inset = y < corner || y >= h - corner ? corner : 0;
    int end = w - inset < last ? w - inset : last;
    for (int x = first; x < last; x++) {
      unsigned char *at = &row[left + x];
      if (x >= inset && x < end) {
        memset(at, 0, end - x);
        x = end - 1;
        continue;
      }
      float cover = ui_mask_coverage(x, y, w, h, radius, samples);
      if (samples == UI_MASK_SAMPLES_4) {
        /* The X11 host quantizes the removal with integer samples. */
        *at = (unsigned char)(*at * (4 - (int)(cover * 4 + 0.5f)) / 4);
      } else {
        *at = (unsigned char)((float)*at * (1 - cover) + 0.5f);
      }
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

static unsigned char *shadow(int w, int h, float radius, float spread, int box_radius,
                             int dx, int dy, UiMaskSamples samples, int *mw, int *mh) {
  int pad = 3 * box_radius + (int)ceilf(fabsf(spread)) + 2;
  int width = w + 2 * pad, height = h + 2 * pad;
  if (mw) {
    *mw = width;
  }
  if (mh) {
    *mh = height;
  }
  if (width <= 0 || height <= 0 ||
      (size_t)width * (size_t)height > 8u * 1024u * 1024u) {
    return NULL;
  }
  /* Three box passes can see at most 3 * box_radius pixels in either
     direction. Beyond the corners, spread and offset, the center rows and
     columns are identical, even after removing the element. Rasterize one
     such row and column. Keep fractional sampling in its original space. */
  int full_width = width, full_height = height;
  int symmetric = radius >= 0 && radius == floorf(radius) && spread == floorf(spread) &&
                  w > 0 && h > 0 && width <= 65536 && height <= 65536;
  if (symmetric && radius < w && radius < h && dx > -w && dx < w && dy > -h && dy < h) {
    int edge = (int)radius + pad;
    int core_w = 2 * (edge + abs(dx)) + 1, core_h = 2 * (edge + abs(dy)) + 1;
    if (w > core_w) {
      w = core_w;
      width = w + 2 * pad;
    }
    if (h > core_h) {
      h = core_h;
      height = h + 2 * pad;
    }
  }
  unsigned char *alpha = malloc((size_t)full_width * (size_t)full_height);
  unsigned char *scratch = malloc((size_t)width * (size_t)height);
  if (!alpha || !scratch) {
    free(alpha);
    free(scratch);
    return NULL;
  }
  float outer = css_shadow_radius(radius, spread);
  /* On the integer grid, every blur pass preserves both mirror axes. The
     padding exceeds the filter radius, even on a one-pixel element. */
  int rows = symmetric ? (height + 1) / 2 : height;
  int columns = symmetric ? (width + 1) / 2 : width;
  float box_w = (float)w + 2 * spread, box_h = (float)h + 2 * spread;
  for (int y = 0; y < rows; y++) {
    unsigned char *row = alpha + (size_t)y * width;
    float at_y = (float)(y - pad) + spread;
    /* Between the corners, each row and each column equals the one before it. */
    if (y && at_y - 1 >= outer && at_y + 1 <= box_h - outer) {
      memcpy(row, row - width, columns);
      continue;
    }
    for (int x = 0; x < columns; x++) {
      float at_x = (float)(x - pad) + spread;
      if (x && at_x - 1 >= outer && at_x + 1 <= box_w - outer) {
        row[x] = row[x - 1];
        continue;
      }
      row[x] =
          (unsigned char)(ui_mask_coverage(at_x, at_y, box_w, box_h, outer, samples) *
                              255 +
                          0.5f);
    }
  }
  if (box_radius) {
    for (int i = 0; i < 3; i++) {
      blur(alpha, scratch, width, height, box_radius, 0, symmetric);
      blur(scratch, alpha, width, height, box_radius, 1, symmetric);
    }
  }
  if (symmetric) {
    for (int y = 0; y < rows; y++) {
      unsigned char *row = alpha + (size_t)y * width;
      for (int x = 0; x < width / 2; x++) {
        row[width - 1 - x] = row[x];
      }
      if (y < height / 2) {
        memcpy(alpha + (size_t)(height - 1 - y) * width, row, width);
      }
    }
  }
  free(scratch);
  remove_interior(alpha, width, height, w, h, radius, pad - dx, pad - dy, samples);
  if (width != full_width || height != full_height) {
    expand_center(alpha, width, height, full_width, full_height);
  }
  return alpha;
}

unsigned char *ui_mask_shadow(int w, int h, int radius, const BoxShadow *s,
                              UiMaskSamples samples, int *mw, int *mh) {
  return shadow(w, h, (float)radius, (float)s->spread, (int)ceilf((float)s->blur * .5f),
                s->x, s->y, samples, mw, mh);
}

unsigned char *ui_mask_shadow_scaled(int w, int h, int radius, const BoxShadow *s,
                                     float scale, UiMaskSamples samples, int *mw,
                                     int *mh) {
  return shadow((int)lroundf((float)w * scale), (int)lroundf((float)h * scale),
                (float)radius * scale, (float)s->spread * scale,
                (int)ceilf((float)s->blur * scale * .5f),
                (int)lroundf((float)s->x * scale), (int)lroundf((float)s->y * scale),
                samples, mw, mh);
}
