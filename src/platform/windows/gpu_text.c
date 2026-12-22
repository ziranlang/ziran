#include "gpu_text.h"
#include "../../ui/text_input.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* The glyph-mask cache, the X11 provider's layout: 1024 sets of 4 ways,
 * a byte budget that flushes whole, and DirectWrite masks uploaded
 * once and drawn with clip-derived UV sub-rects. A mask holds device pixels,
 * so its place and its clip are whole ones too: anything else would smear the
 * coverage of neighboring stripes. */

/* A screen of 3840 x 2160 pixels full of text takes 33 MB. */
enum { TEXT_SETS = 1024, TEXT_WAYS = 4, TEXT_BYTES = 64 << 20 };

/* An image has at most 16384 pixels a side. */
enum { LINE_PIXELS = 12000 };

typedef struct {
  uint64_t hash, font, used;
  float spacing, scale;
  int password, kind, left, top, w, h, width;
  GpuImage *mask;
  char *text;
} TextMask;

static struct {
  TextMask entries[TEXT_SETS][TEXT_WAYS];
  size_t bytes;
  uint64_t clock;
} cache;

static void text_discard(TextMask *entry) {
  if (entry->mask) {
    cache.bytes -= (size_t)entry->w * entry->h * 4;
  }
  gpu_image_release(entry->mask);
  free(entry->text);
  memset(entry, 0, sizeof *entry);
}

void windows_gpu_text_close(void) {
  for (int set = 0; set < TEXT_SETS; set++) {
    for (int way = 0; way < TEXT_WAYS; way++) {
      text_discard(&cache.entries[set][way]);
    }
  }
  cache.clock = 0;
}

static uint64_t text_hash(const WindowsTextFont *font, const char *value, float spacing,
                          int password, float scale, int kind) {
  uint64_t hash = 1469598103934665603ull ^ font->cache_id;
  uint32_t bits[2];
  memcpy(bits, &spacing, sizeof spacing);
  memcpy(bits + 1, &scale, sizeof scale);
  hash = (hash ^ bits[0]) * 1099511628211ull;
  hash = (hash ^ bits[1]) * 1099511628211ull;
  hash = (hash ^ (unsigned)(password | kind << 1)) * 1099511628211ull;
  for (const unsigned char *p = (const unsigned char *)value; *p; p++) {
    hash = (hash ^ *p) * 1099511628211ull;
  }
  return hash;
}

static TextMask *text_raster(WindowsTextFont *font, const char *value, float spacing,
                             int password, float scale, int kind) {
  uint64_t hash = text_hash(font, value, spacing, password, scale, kind);
  TextMask *set = cache.entries[hash % TEXT_SETS], *slot = &set[0];
  for (int way = 0; way < TEXT_WAYS; way++) {
    TextMask *entry = &set[way];
    if (entry->text && entry->hash == hash && entry->font == font->cache_id &&
        entry->spacing == spacing && entry->password == password &&
        entry->scale == scale && entry->kind == kind && !strcmp(entry->text, value)) {
      entry->used = ++cache.clock;
      return entry;
    }
    if (entry->used < slot->used) {
      slot = entry;
    }
  }
  text_discard(slot);
  char *masked = password ? text_input_mask(value) : NULL;
  const char *shown = password ? masked : value;
  if (!shown) {
    return NULL;
  }
  size_t length = strlen(shown);
  GpuPixels pixels = {0};
  int left = 0, top = 0;
  if (!windows_text_mask(font, shown, length, spacing, scale, kind, &pixels, &left,
                         &top)) {
    free(masked);
    return NULL;
  }
  TextMask entry = {.hash = hash,
                    .font = font->cache_id,
                    .spacing = spacing,
                    .scale = scale,
                    .password = password,
                    .kind = kind,
                    .left = left,
                    .top = top,
                    .w = pixels.width,
                    .h = pixels.height,
                    .width = windows_text_width(font, shown, length, spacing)};
  entry.text = strdup(value);
  if (!entry.text) {
    free((void *)pixels.pixels);
    free(masked);
    return NULL;
  }
  if (pixels.pixels) {
    entry.mask = gpu_image_create(&pixels);
    free((void *)pixels.pixels);
    pixels.pixels = NULL;
    if (!entry.mask) {
      free(entry.text);
      free(masked);
      return NULL;
    }
    if (cache.bytes + (size_t)entry.w * entry.h * 4 > TEXT_BYTES) {
      for (int set = 0; set < TEXT_SETS; set++) {
        for (int way = 0; way < TEXT_WAYS; way++) {
          text_discard(&cache.entries[set][way]);
        }
      }
    }
    cache.bytes += (size_t)entry.w * entry.h * 4;
  }
  free(masked);
  entry.used = ++cache.clock;
  *slot = entry;
  return slot;
}

int windows_gpu_line(GpuBuilder *builder, float x, float y, float w, float h,
                     unsigned long color, float scale) {
  gpu_builder_align(builder, &x, &y);
  w = fmaxf(1, roundf(w * scale)) / scale;
  h = fmaxf(1, roundf(h * scale)) / scale;
  return gpu_builder_rect(builder, x, y, w, h, 0, 0, color, 0);
}

/* The part of a mask inside the clip, in the mask's own pixels. Both edges round
 * like the edges of a filled rectangle, so text ends where its box does. */
static int text_visible(const TextMask *mask, const AppText *text, float scale, float x,
                        float y, float part[4]) {
  part[0] = part[1] = 0;
  part[2] = (float)mask->w;
  part[3] = (float)mask->h;
  if (text->clip_w > 0) {
    part[0] = fmaxf(0, roundf((text->clip_x - x) * scale));
    part[1] = fmaxf(0, roundf((text->clip_y - y) * scale));
    part[2] = fminf(part[2], roundf((text->clip_x + text->clip_w - x) * scale));
    part[3] = fminf(part[3], roundf((text->clip_y + text->clip_h - y) * scale));
  }
  return part[2] > part[0] && part[3] > part[1];
}

/* Where to divide a line that may be wider than an image can be, or 0. */
static size_t text_half(const AppText *text, float pixels) {
  size_t length = strlen(text->text), half = length / 2;
  if (text->password || length * pixels <= LINE_PIXELS) {
    return 0;
  }
  while (half && (text->text[half] & 0xc0) == 0x80) {
    half--; /* never inside a character */
  }
  return half;
}

static int text_halves(GpuBuilder *builder, WindowsTextFont *font, const AppText *text,
                       size_t half, float scale) {
  AppText part = *text;
  part.text = malloc(half + 1);
  if (!part.text) {
    return 0;
  }
  memcpy(part.text, text->text, half);
  part.text[half] = 0;
  int ok = windows_gpu_text(builder, font, &part, scale);
  part.x += windows_text_width(font, part.text, half, text->letter_spacing) +
            (int)lroundf(text->letter_spacing);
  free(part.text);
  part.text = text->text + half;
  return ok && windows_gpu_text(builder, font, &part, scale);
}

int windows_gpu_text(GpuBuilder *builder, WindowsTextFont *font, const AppText *text,
                     float scale) {
  if (!text->text) {
    return 0;
  }
  size_t half = text_half(text, font->size * scale);
  if (half) {
    return text_halves(builder, font, text, half, scale);
  }
  int kind = windows_text_kind(font, scale, gpu_builder_text_kind(builder));
  TextMask *raster =
      text_raster(font, text->text, text->letter_spacing, text->password, scale, kind);
  if (!raster) {
    return 0;
  }
  AppClip clip = {0, 0, 1 << 30, 1 << 30};
  if (text->clip_w > 0) {
    clip = (AppClip){text->clip_x, text->clip_y, text->clip_w, text->clip_h};
  }
  if (raster->mask) {
    float x = (float)text->x, y = (float)(text->y + font->ascent), part[4];
    gpu_builder_align(builder, &x, &y);
    x += raster->left / scale;
    y += raster->top / scale;
    if (text_visible(raster, text, scale, x, y, part) &&
        !gpu_builder_text_image(
            builder, raster->mask, x + part[0] / scale, y + part[1] / scale,
            (part[2] - part[0]) / scale, (part[3] - part[1]) / scale, text->color,
            windows_text_contrast(font, kind, text->color), part[0] / raster->w,
            part[1] / raster->h, part[2] / raster->w, part[3] / raster->h)) {
      return 0;
    }
  }
  if (text->decoration) {
    const unsigned kinds[] = {DECORATION_UNDERLINE, DECORATION_LINE_THROUGH};
    const int y[] = {text->y + font->ascent + font->descent / 2 + 1,
                     text->y + font->ascent - font->ascent / 3};
    for (int i = 0; i < 2; ++i) {
      if (!(text->decoration & kinds[i])) {
        continue;
      }
      AppClip line =
          app_clip_intersect((AppClip){text->x, y[i], raster->width, 1}, clip);
      if (line.w > 0 && line.h > 0 &&
          !windows_gpu_line(builder, (float)line.x, (float)line.y, (float)line.w,
                            (float)line.h, text->decoration_color, scale)) {
        return 0;
      }
    }
  }
  return 1;
}
