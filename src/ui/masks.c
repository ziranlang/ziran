#include "masks.h"

#include <math.h>
#include <stdlib.h>

/* One rasterizer for the UI core's rounded coverage masks and blurred box
   shadows: love paints them as textures, the X11 host uploads them as A8
   pixmaps and the Android host draws them as bitmaps. The hosts sample at
   different densities, so each keeps its exact current pixels. */

float ui_mask_coverage(float x, float y, float w, float h, float r,
                       UiMaskSamples samples) {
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

void ui_mask_blur(const unsigned char *in, unsigned char *out, int w, int h, int radius,
                  int vertical) {
  int rows = vertical ? w : h, columns = vertical ? h : w;
  int step = vertical ? w : 1, row_step = vertical ? 1 : w, diameter = 2 * radius + 1;
  for (int row = 0; row < rows; row++) {
    int base = row * row_step, sum = 0;
    for (int x = 0; x <= radius && x < columns; x++) {
      sum += in[base + x * step];
    }
    for (int x = 0; x < columns; x++) {
      out[base + x * step] = (unsigned char)((sum + diameter / 2) / diameter);
      if (x - radius >= 0) {
        sum -= in[base + (x - radius) * step];
      }
      if (x + radius + 1 < columns) {
        sum += in[base + (x + radius + 1) * step];
      }
    }
  }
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
  size_t size = (size_t)width * (size_t)height;
  unsigned char *alpha = calloc(size, 1), *scratch = malloc(size);
  if (!alpha || !scratch) {
    free(alpha);
    free(scratch);
    return NULL;
  }
  float outer = fmaxf(0, radius + spread);
  for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
      float cover = ui_mask_coverage((float)(x - pad) + spread,
                                     (float)(y - pad) + spread, (float)w + 2 * spread,
                                     (float)h + 2 * spread, outer, samples);
      alpha[(size_t)y * (size_t)width + (size_t)x] =
          (unsigned char)(cover * 255 + 0.5f);
    }
  }
  if (box_radius) {
    for (int i = 0; i < 3; i++) {
      ui_mask_blur(alpha, scratch, width, height, box_radius, 0);
      ui_mask_blur(scratch, alpha, width, height, box_radius, 1);
    }
  }
  /* Outer box shadows never cover the inside of a transparent element. */
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      float cover = ui_mask_coverage((float)x, (float)y, (float)w, (float)h,
                                     (float)radius, samples);
      int px = x + pad - dx, py = y + pad - dy;
      if (px >= 0 && py >= 0 && px < width && py < height) {
        unsigned char *at = &alpha[(size_t)py * (size_t)width + (size_t)px];
        if (samples == UI_MASK_SAMPLES_4) {
          /* The X11 host quantizes the removal with integer samples. */
          *at = (unsigned char)(*at * (4 - (int)(cover * 4 + 0.5f)) / 4);
        } else {
          *at = (unsigned char)((float)*at * (1 - cover) + 0.5f);
        }
      }
    }
  }
  free(scratch);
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
