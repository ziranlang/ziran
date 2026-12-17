#include "gpu_capture.h"
#include "../../ui/text_input.h"
#include <emscripten.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TEXT_ENTRIES = 1024, TEXT_BYTES = 16 << 20, TEXT_TILE = 1000 };

typedef struct {
  char *key;
  size_t length;
  uint64_t hash, used;
  unsigned char *mask;
  float metrics[7];
  size_t bytes;
} TextRaster;

static struct {
  TextRaster *entries;
  size_t count, capacity, bytes;
  uint64_t clock;
} texts;

EM_JS_DEPS(web_gpu_text, "$UTF8ToString");

EM_JS(void, web_text_measure,
      (const char *font, double spacing, double scale, const char *text, float *out), {
        const canvas =
            Module.zxTextCanvas || (Module.zxTextCanvas = new OffscreenCanvas(1, 1));
        const context = Module.zxTextContext ||
                        (Module.zxTextContext =
                             canvas.getContext("2d", {willReadFrequently : true}));
        context.font = UTF8ToString(font);
        context.letterSpacing = spacing + "px";
        const metrics = context.measureText(UTF8ToString(text));
        const left = Math.floor(-metrics.actualBoundingBoxLeft) - 1;
        const right = Math.ceil(metrics.actualBoundingBoxRight) + 1;
        const top = Math.floor(-metrics.actualBoundingBoxAscent) - 1;
        const bottom = Math.ceil(metrics.actualBoundingBoxDescent) + 1;
        HEAPF32.set(
            [
              left, top, Math.max(1, Math.ceil((right - left) * scale)),
              Math.max(1, Math.ceil((bottom - top) * scale)),
              metrics.fontBoundingBoxAscent, metrics.fontBoundingBoxDescent,
              metrics.width
            ],
            out >> 2);
      });

EM_JS(void, web_text_draw,
      (const char *font, double spacing, double scale, const char *text, double left,
       double top, int width, int height, unsigned char *out),
      {
        const canvas = Module.zxTextCanvas;
        const context = Module.zxTextContext;
        canvas.width = width;
        canvas.height = height;
        context.font = UTF8ToString(font);
        context.letterSpacing = spacing + "px";
        context.fillStyle = "#fff";
        context.textBaseline = "alphabetic";
        context.setTransform(scale, 0, 0, scale, -left * scale, -top * scale);
        context.fillText(UTF8ToString(text), 0, 0);
        const data = context.getImageData(0, 0, width, height).data;
        for (let i = 0; i < width * height; i++) {
          HEAPU8[out + i] = data[i * 4 + 3];
        }
        Module.zxTextRasters = (Module.zxTextRasters || 0) + 1;
      });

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
    free(t->mask);
    *t = texts.entries[--texts.count];
  }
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
  int width = (int)entry.metrics[2], height = (int)entry.metrics[3];
  entry.bytes = (size_t)width * (size_t)height;
  entry.mask = width > 0 && height > 0 && width <= 16384 && height <= 16384
                   ? malloc(entry.bytes)
                   : NULL;
  if (!entry.mask) {
    free(key);
    return NULL;
  }
  web_text_draw(font, spacing, scale, value, entry.metrics[0], entry.metrics[1], width,
                height, entry.mask);
  evict(entry.bytes);
  if (texts.count == texts.capacity) {
    size_t capacity = texts.capacity ? texts.capacity * 2 : 64;
    TextRaster *grown = realloc(texts.entries, capacity * sizeof *grown);
    if (!grown) {
      free(entry.key);
      free(entry.mask);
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

static uint32_t tint(unsigned long color) {
  unsigned alpha = color == STYLE_TRANSPARENT ? 0 : style_background_alpha(color);
  return (uint32_t)(color & 0xffffffu) << 8 | alpha;
}

static int emit(GpuBuilder *b, const TextRaster *t, const AppText *text, float scale,
                float x0, float y0) {
  int width = (int)t->metrics[2], height = (int)t->metrics[3];
  int left = 0, top = 0, right = width, bottom = height;
  if (text->clip_w > 0) {
    left = (int)floorf(fmaxf(0, (text->clip_x - x0) * scale));
    top = (int)floorf(fmaxf(0, (text->clip_y - y0) * scale));
    right = (int)ceilf(fminf(width, (text->clip_x + text->clip_w - x0) * scale));
    bottom = (int)ceilf(fminf(height, (text->clip_y + text->clip_h - y0) * scale));
  }
  uint32_t color = tint(text->color);
  for (int y = top; y < bottom; y += TEXT_TILE) {
    for (int x = left; x < right; x += TEXT_TILE) {
      int w = right - x < TEXT_TILE ? right - x : TEXT_TILE;
      int h = bottom - y < TEXT_TILE ? bottom - y : TEXT_TILE;
      GpuPixels tile = {t->mask + (size_t)y * width + x, w, h, (size_t)width, 1};
      if (!gpu_builder_texture(b, &tile, x0 + x / scale, y0 + y / scale, w / scale,
                               h / scale, 0, color)) {
        return 0;
      }
    }
  }
  return 1;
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
  char font[512];
  snprintf(font, sizeof font, "%s%d %dpx %s", text->italic ? "italic " : "",
           text->weight ? text->weight * 10 : 400, text->size, family);
  const TextRaster *t = raster(font, text->letter_spacing, scale, value);
  free(masked);
  if (!t) {
    return 0;
  }
  float ascent = t->metrics[4], descent = t->metrics[5], baseline = text->y + ascent;
  float x0 = text->x + t->metrics[0], y0 = baseline + t->metrics[1];
  if (!emit(b, t, text, scale, x0, y0)) {
    return 0;
  }
  const unsigned kinds[] = {DECORATION_UNDERLINE, DECORATION_LINE_THROUGH};
  const float lines[] = {baseline + descent / 2 + 1, baseline - ascent / 3};
  for (int i = 0; i < 2; i++) {
    if (!(text->decoration & kinds[i])) {
      continue;
    }
    AppClip line = {text->x, (int)lines[i], (int)ceilf(t->metrics[6]), 1};
    if (text->clip_w > 0) {
      line = app_clip_intersect(
          line, (AppClip){text->clip_x, text->clip_y, text->clip_w, text->clip_h});
    }
    if (line.w > 0 && line.h > 0 &&
        !gpu_builder_rect(b, line.x, line.y, line.w, line.h, 0, 0,
                          text->decoration_color, 0)) {
      return 0;
    }
  }
  return 1;
}
