#include "gpu_capture.h"
#include "../../platform.h"
#include "../../ui/text_input.h"
#include "../gpu/controls.h"
#include <emscripten.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void web_text_measure(const char *, double, double, const char *, float *);
int web_text_draw(const char *, double, double, const char *, double, double, int, int,
                  unsigned char *);
void web_text_colors(const char *, int, int, unsigned char *, unsigned char *);

enum { TEXT_ENTRIES = 1024, TEXT_BYTES = 16 << 20 };

typedef struct {
  char *key;
  size_t length;
  uint64_t hash, used;
  GpuImage *mask, *colors; /* the text's own color, and emoji */
  float metrics[7];
  size_t bytes;
} TextRaster;

static struct {
  TextRaster *entries;
  size_t count, capacity, bytes;
  uint64_t clock;
} texts;

static uint64_t hash(const char *p, size_t n) {
  uint64_t h = 14695981039346656037ull;
  for (size_t i = 0; i < n; i++) {
    h = (h ^ (unsigned char)p[i]) * 1099511628211ull;
  }
  return h;
}

static void evict(size_t bytes) {
  while (texts.count &&
         (texts.count == TEXT_ENTRIES || texts.bytes + bytes > TEXT_BYTES)) {
    size_t oldest = 0;
    for (size_t i = 1; i < texts.count; i++) {
      if (texts.entries[i].used < texts.entries[oldest].used) {
        oldest = i;
      }
    }
    TextRaster *t = &texts.entries[oldest];
    texts.bytes -= t->bytes;
    free(t->key);
    gpu_image_release(t->mask);
    gpu_image_release(t->colors);
    *t = texts.entries[--texts.count];
  }
}

/* Draws one line into its mask and, where glyphs bring colors, a picture of those. */
static int rasterize(TextRaster *t, const char *font, float spacing, float scale,
                     const char *value) {
  int width = (int)t->metrics[2], height = (int)t->metrics[3];
  if (width <= 0 || height <= 0 || width > 16384 || height > 16384) {
    return 0;
  }
  t->bytes = (size_t)width * (size_t)height;
  unsigned char *mask = malloc(t->bytes), *colors = NULL;
  int ok = mask != NULL;
  if (ok && web_text_draw(font, spacing, scale, value, t->metrics[0], t->metrics[1],
                          width, height, mask)) {
    colors = malloc(t->bytes * 4);
    ok = colors != NULL;
    if (ok) {
      web_text_colors(value, width, height, mask, colors);
      t->colors = gpu_image_create(
          &(GpuPixels){colors, width, height, (size_t)width * 4, GPU_COLOR});
      ok = t->colors != NULL;
      t->bytes *= 5;
    }
  }
  if (ok) {
    t->mask =
        gpu_image_create(&(GpuPixels){mask, width, height, (size_t)width, GPU_MASK});
  }
  free(mask);
  free(colors);
  if (!t->mask) {
    gpu_image_release(t->colors);
    return 0;
  }
  return 1;
}

void web_gpu_forget_text(void) {
  evict(TEXT_BYTES);
}

static const TextRaster *raster(const char *font, float spacing, float scale,
                                const char *value) {
  char numbers[64];
  int prefix = snprintf(numbers, sizeof numbers, "\n%.4f %.4f\n", spacing, scale);
  size_t font_length = strlen(font), value_length = strlen(value);
  size_t length = font_length + (size_t)prefix + value_length;
  char *key = malloc(length + 1);
  if (!key) {
    return NULL;
  }
  memcpy(key, font, font_length);
  memcpy(key + font_length, numbers, (size_t)prefix);
  memcpy(key + font_length + prefix, value, value_length + 1);
  uint64_t h = hash(key, length);
  for (size_t i = 0; i < texts.count; i++) {
    TextRaster *t = &texts.entries[i];
    if (t->hash == h && t->length == length && !memcmp(t->key, key, length)) {
      free(key);
      t->used = ++texts.clock;
      return t;
    }
  }
  TextRaster entry = {.key = key, .length = length, .hash = h};
  web_text_measure(font, spacing, scale, value, entry.metrics);
  if (!rasterize(&entry, font, spacing, scale, value)) {
    free(key);
    return NULL;
  }
  evict(entry.bytes);
  if (texts.count == texts.capacity) {
    size_t capacity = texts.capacity ? texts.capacity * 2 : 64;
    TextRaster *grown = realloc(texts.entries, capacity * sizeof *grown);
    if (!grown) {
      free(entry.key);
      gpu_image_release(entry.mask);
      gpu_image_release(entry.colors);
      return NULL;
    }
    texts.entries = grown;
    texts.capacity = capacity;
  }
  entry.used = ++texts.clock;
  texts.entries[texts.count] = entry;
  texts.bytes += entry.bytes;
  return &texts.entries[texts.count++];
}

static int emit(GpuBuilder *b, const TextRaster *t, const AppText *text, float scale,
                float x0, float y0) {
  float width = t->metrics[2], height = t->metrics[3];
  float left = 0, top = 0, right = width, bottom = height;
  if (text->clip_w > 0) {
    left = floorf(fmaxf(0, (text->clip_x - x0) * scale));
    top = floorf(fmaxf(0, (text->clip_y - y0) * scale));
    right = ceilf(fminf(width, (text->clip_x + text->clip_w - x0) * scale));
    bottom = ceilf(fminf(height, (text->clip_y + text->clip_h - y0) * scale));
  }
  if (right <= left || bottom <= top) {
    return 1;
  }
  float x = x0 + left / scale, y = y0 + top / scale;
  float w = (right - left) / scale, h = (bottom - top) / scale;
  float u0 = left / width, v0 = top / height, u1 = right / width, v1 = bottom / height;
  return (!t->colors || gpu_builder_text_colors(b, t->colors, text->color, x, y, w, h,
                                                u0, v0, u1, v1)) &&
         gpu_builder_glyph_image(b, t->mask, x, y, w, h, text->color, u0, v0, u1, v1);
}

void web_gpu_font(char *out, size_t capacity, const char *family, float size,
                  int weight, int italic) {
  snprintf(out, capacity, "%s%d %gpx %s", italic ? "italic " : "",
           weight == 1    ? 700
           : weight >= 10 ? weight * 10
                          : 400,
           size, family);
}

int web_gpu_capture_text(void *user, GpuBuilder *b, const AppText *text) {
  WebGpuCapture *host = user;
  const char *family = host->family ? host->family(host->user, text->font) : NULL;
  if (!family || !text->text) {
    return 0;
  }
  char *masked = text->password ? text_input_mask(text->text) : NULL;
  const char *value = text->password ? masked : text->text;
  if (!value) {
    return 0;
  }
  if (!*value) {
    free(masked);
    return 1;
  }
  float scale = host->scale > 0 ? host->scale : 1;
  char font[640];
  web_gpu_font(font, sizeof font, family, text->size, text->weight, text->italic);
  const TextRaster *t = raster(font, text->letter_spacing, scale, value);
  free(masked);
  if (!t) {
    return 0;
  }
  float ascent = t->metrics[4], descent = t->metrics[5], baseline = text->y + ascent;
  // Place the baseline once on the device grid. The guard and ink offsets
  // are whole raster pixels so filtering cannot soften the glyph a second time.
  float origin = text->x;
  gpu_builder_align(b, &origin, &baseline);
  float x0 = origin + t->metrics[0] / scale, y0 = baseline + t->metrics[1] / scale;
  if (!emit(b, t, text, scale, x0, y0)) {
    return 0;
  }
  return gpu_text_decoration(b, text, ascent, descent, t->metrics[6]);
}

unsigned long web_gpu_control_text(AppAppearance appearance, unsigned long color) {
  return gpu_control_text(appearance, color);
}

int web_gpu_capture_box(void *user, GpuBuilder *b, const AppRect *r) {
  return gpu_control_box(web_gpu_capture_text, user, b, r);
}

int web_gpu_capture_button(void *user, GpuBuilder *b, const AppButton *button) {
  return gpu_control_button(web_gpu_capture_text, user, b, button);
}

int web_gpu_capture_editor(void *user, GpuBuilder *b, const AppEditor *editor) {
  return gpu_editor_paint(user, b, editor, web_gpu_capture_text);
}
