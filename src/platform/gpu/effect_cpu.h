#ifndef ZIRAN_GPU_EFFECT_CPU_H
#define ZIRAN_GPU_EFFECT_CPU_H
#include "../../ui/effect.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* The shader of effect.h for windows that the CPU draws. A pixel holds alpha, red,
 * green and blue from the highest byte down, the colors multiplied by alpha. */
static inline float effect_channel(uint32_t pixel, int shift) {
  return (float)(pixel >> shift & 255) / 255;
}

static inline uint32_t effect_pixel(const float c[4]) {
  uint32_t out = 0;
  static const int shifts[] = {16, 8, 0, 24};
  for (int i = 0; i < 4; i++) {
    out |= (uint32_t)(fminf(1, fmaxf(0, c[i])) * 255 + .5f) << shifts[i];
  }
  return out;
}

static float effect_lum(const float *c) {
  return .3f * c[0] + .59f * c[1] + .11f * c[2];
}

static float effect_least(const float *c) {
  return fminf(c[0], fminf(c[1], c[2]));
}

static float effect_most(const float *c) {
  return fmaxf(c[0], fmaxf(c[1], c[2]));
}

/* C with the saturation S unless that is below zero, and the luminosity L. */
static void effect_tone(const float *c, float s, float l, float *out) {
  float low = effect_least(c), range = effect_most(c) - low;
  for (int i = 0; i < 3; i++) {
    out[i] = s < 0 ? c[i] : range > 0 ? (c[i] - low) * s / range : 0;
  }
  float add = l - effect_lum(out);
  for (int i = 0; i < 3; i++) {
    out[i] += add;
  }
  float least = effect_least(out), most = effect_most(out);
  for (int i = 0; i < 3; i++) {
    if (least < 0) {
      out[i] = l + (out[i] - l) * l / (l - least);
    }
    if (most > 1) {
      out[i] = l + (out[i] - l) * (1 - l) / (most - l);
    }
  }
}

static float effect_blended(int mode, float b, float s) {
  switch (mode) {
  case BLEND_MULTIPLY:
    return b * s;
  case BLEND_SCREEN:
    return b + s - b * s;
  case BLEND_OVERLAY:
    return effect_blended(BLEND_HARD_LIGHT, s, b);
  case BLEND_DARKEN:
    return fminf(b, s);
  case BLEND_LIGHTEN:
    return fmaxf(b, s);
  case BLEND_COLOR_DODGE:
    return b <= 0 ? 0 : s >= 1 ? 1 : fminf(1, b / (1 - s));
  case BLEND_COLOR_BURN:
    return b >= 1 ? 1 : s <= 0 ? 0 : 1 - fminf(1, (1 - b) / s);
  case BLEND_HARD_LIGHT:
    return s <= .5f ? 2 * b * s : 1 - 2 * (1 - b) * (1 - s);
  case BLEND_SOFT_LIGHT: {
    if (s <= .5f) {
      return b - (1 - 2 * s) * b * (1 - b);
    }
    float d = b <= .25f ? ((16 * b - 12) * b + 4) * b : sqrtf(b);
    return b + (2 * s - 1) * (d - b);
  }
  case BLEND_DIFFERENCE:
    return fabsf(b - s);
  case BLEND_EXCLUSION:
    return b + s - 2 * b * s;
  default:
    return s;
  }
}

static uint32_t effect_blend_pixel(int mode, uint32_t under, uint32_t over) {
  static const int shifts[] = {16, 8, 0};
  float a = effect_channel(over, 24), below = effect_channel(under, 24);
  float s[3], b[3], mixed[3], out[4] = {0, 0, 0, a};
  if (a <= 0) {
    return over;
  }
  for (int i = 0; i < 3; i++) {
    s[i] = effect_channel(over, shifts[i]);
    b[i] = effect_channel(under, shifts[i]);
    if (mode == BLEND_PLUS_LIGHTER) {
      /* The renderer adds what is below times 1 - alpha. */
      out[i] = fminf(1, s[i] + b[i]) - b[i] * (1 - a);
    }
    s[i] /= a;
    b[i] = below > 0 ? b[i] / below : 0;
  }
  if (mode == BLEND_PLUS_LIGHTER) {
    return effect_pixel(out);
  }
  if (mode == BLEND_HUE) {
    effect_tone(s, effect_most(b) - effect_least(b), effect_lum(b), mixed);
  } else if (mode == BLEND_SATURATION) {
    effect_tone(b, effect_most(s) - effect_least(s), effect_lum(b), mixed);
  } else if (mode == BLEND_COLOR) {
    effect_tone(s, -1, effect_lum(b), mixed);
  } else if (mode == BLEND_LUMINOSITY) {
    effect_tone(b, -1, effect_lum(s), mixed);
  } else {
    for (int i = 0; i < 3; i++) {
      mixed[i] = effect_blended(mode, b[i], s[i]);
    }
  }
  for (int i = 0; i < 3; i++) {
    float full = fminf(1, fmaxf(0, mixed[i]));
    out[i] = a * (s[i] + (full - s[i]) * below);
  }
  return effect_pixel(out);
}

static uint32_t effect_colored(const float *m, uint32_t pixel) {
  float a = effect_channel(pixel, 24), in[5] = {0, 0, 0, a, 1}, out[4];
  static const int shifts[] = {16, 8, 0};
  for (int i = 0; i < 3; i++) {
    in[i] = a > 0 ? effect_channel(pixel, shifts[i]) / a : 0;
  }
  for (int row = 0; row < 4; row++) {
    out[row] = 0;
    for (int i = 0; i < 5; i++) {
      out[row] += m[row * 5 + i] * in[i];
    }
    out[row] = fminf(1, fmaxf(0, out[row]));
  }
  for (int i = 0; i < 3; i++) {
    out[i] *= out[3];
  }
  return effect_pixel(out);
}

/* Blurs W by H numbers, four of each pixel, along the rows and then the columns. */
static int effect_soften(float *px, int w, int h, float sigma) {
  int reach = (int)ceilf(3 * sigma), longest = w > h ? w : h;
  if (sigma <= 0) {
    return 1;
  }
  float *weights = malloc((size_t)(reach + 1) * sizeof *weights);
  float *line = malloc((size_t)longest * 4 * sizeof *line);
  if (!weights || !line) {
    free(weights);
    free(line);
    return 0;
  }
  float all = 0;
  for (int i = 0; i <= reach; i++) {
    weights[i] = expf(-.5f * (float)(i * i) / (sigma * sigma));
    all += i ? 2 * weights[i] : weights[i];
  }
  for (int turn = 0; turn < 2; turn++) {
    int length = turn ? h : w, lines = turn ? w : h;
    size_t step = turn ? (size_t)w * 4 : 4, next = turn ? 4 : (size_t)w * 4;
    for (int at = 0; at < lines; at++) {
      float *first = px + at * next;
      for (int i = 0; i < length; i++) {
        float sum[4] = {0};
        int from = i > reach ? i - reach : 0,
            to = i + reach < length ? i + reach : length - 1;
        for (int j = from; j <= to; j++) {
          float weight = weights[abs(j - i)];
          for (int k = 0; k < 4; k++) {
            sum[k] += weight * first[j * step + (size_t)k];
          }
        }
        for (int k = 0; k < 4; k++) {
          line[i * 4 + k] = sum[k] / all;
        }
      }
      for (int i = 0; i < length; i++) {
        memcpy(first + i * step, line + (size_t)i * 4, 4 * sizeof *line);
      }
    }
  }
  free(weights);
  free(line);
  return 1;
}

static int effect_blur(uint32_t *layer, int stride, const int *rect,
                       const AppEffect *effect, float sigma, float dx, float dy) {
  static const int shifts[] = {16, 8, 0, 24};
  int w = rect[2] - rect[0], h = rect[3] - rect[1];
  if (w <= 0 || h <= 0) {
    return 1;
  }
  float *px = malloc((size_t)w * (size_t)h * 4 * sizeof *px);
  if (!px) {
    return 0;
  }
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      uint32_t pixel = layer[(size_t)(y + rect[1]) * stride + x + rect[0]];
      for (int k = 0; k < 4; k++) {
        px[((size_t)y * w + x) * 4 + k] = effect_channel(pixel, shifts[k]);
      }
    }
  }
  int ok = effect_soften(px, w, h, sigma);
  int shadow = effect->kind == EFFECT_SHADOW, right = (int)roundf(dx),
      down = (int)roundf(dy);
  const float *color = effect->value + 3;
  for (int y = 0; ok && y < h; y++) {
    for (int x = 0; x < w; x++) {
      uint32_t *pixel = &layer[(size_t)(y + rect[1]) * stride + x + rect[0]];
      if (!shadow) {
        *pixel = effect_pixel(px + ((size_t)y * w + x) * 4);
        continue;
      }
      int fx = x - right, fy = y - down;
      float a = fx < 0 || fy < 0 || fx >= w || fy >= h
                    ? 0
                    : px[((size_t)fy * w + fx) * 4 + 3] * color[3];
      float rest = (1 - effect_channel(*pixel, 24)) * a, out[4];
      for (int k = 0; k < 4; k++) {
        out[k] = effect_channel(*pixel, shifts[k]) + (k < 3 ? color[k] : 1) * rest;
      }
      *pixel = effect_pixel(out);
    }
  }
  free(px);
  return ok;
}

/* Changes the pixels of LAYER within RECT, which are STRIDE wide. UNDER is what the
 * layer comes on. SIGMA, DX and DY are in pixels. */
static int effect_apply(uint32_t *layer, const uint32_t *under, int stride,
                        const int *rect, const AppEffect *effect, float sigma, float dx,
                        float dy) {
  if (effect->kind == EFFECT_BLUR || effect->kind == EFFECT_SHADOW) {
    return effect_blur(layer, stride, rect, effect, sigma, dx, dy);
  }
  for (int y = rect[1]; y < rect[3]; y++) {
    for (int x = rect[0]; x < rect[2]; x++) {
      size_t at = (size_t)y * stride + x;
      layer[at] = effect->kind == EFFECT_COLORS
                      ? effect_colored(effect->value, layer[at])
                      : effect_blend_pixel((int)effect->value[0], under[at], layer[at]);
    }
  }
  return 1;
}
#endif
