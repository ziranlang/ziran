#include "gpu_text.h"
#include "../../ui/text_input.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* The glyph-mask cache, the X11 provider's layout: 1024 sets of 4 ways,
 * a 32MB byte budget that flushes whole, and DirectWrite masks uploaded
 * once and drawn with clip-derived UV sub-rects. Decorations stay plain
 * 1px rects off the same ascent and descent the masks were measured
 * with. */

enum { TEXT_SETS = 1024, TEXT_WAYS = 4, TEXT_BYTES = 32 << 20 };

typedef struct {
  uint64_t hash, font, used;
  float spacing;
  int password, left, top, w, h, width;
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
    cache.bytes -= (size_t)entry->w * entry->h;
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

static uint64_t text_hash(const WindowsTextFont *font, const char *value,
                          float spacing, int password) {
  uint64_t hash = 1469598103934665603ull ^ font->cache_id;
  uint32_t bits;
  memcpy(&bits, &spacing, sizeof bits);
  hash = (hash ^ bits) * 1099511628211ull;
  hash = (hash ^ (unsigned)password) * 1099511628211ull;
  for (const unsigned char *p = (const unsigned char *)value; *p; p++) {
    hash = (hash ^ *p) * 1099511628211ull;
  }
  return hash;
}

static TextMask *text_raster(WindowsTextFont *font, const char *value,
                             float spacing, int password) {
  uint64_t hash = text_hash(font, value, spacing, password);
  TextMask *set = cache.entries[hash % TEXT_SETS], *slot = &set[0];
  for (int way = 0; way < TEXT_WAYS; way++) {
    TextMask *entry = &set[way];
    if (entry->text && entry->hash == hash && entry->font == font->cache_id &&
        entry->spacing == spacing && entry->password == password &&
        !strcmp(entry->text, value)) {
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
  if (!windows_text_mask(font, shown, length, spacing, &pixels, &left, &top)) {
    free(masked);
    return NULL;
  }
  TextMask entry = {.hash = hash,
                    .font = font->cache_id,
                    .spacing = spacing,
                    .password = password,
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
    if (cache.bytes + (size_t)entry.w * entry.h > TEXT_BYTES) {
      for (int set = 0; set < TEXT_SETS; set++) {
        for (int way = 0; way < TEXT_WAYS; way++) {
          text_discard(&cache.entries[set][way]);
        }
      }
    }
    cache.bytes += (size_t)entry.w * entry.h;
  }
  free(masked);
  entry.used = ++cache.clock;
  *slot = entry;
  return slot;
}

int windows_gpu_text(GpuBuilder *builder, WindowsTextFont *font,
                     const AppText *text) {
  if (!text->text) {
    return 0;
  }
  TextMask *raster =
      text_raster(font, text->text, text->letter_spacing, text->password);
  if (!raster) {
    return 0;
  }
  AppClip clip = {0, 0, 1 << 30, 1 << 30};
  if (text->clip_w > 0) {
    clip = (AppClip){text->clip_x, text->clip_y, text->clip_w, text->clip_h};
  }
  if (raster->mask) {
    AppClip box = {text->x + raster->left, text->y + raster->top, raster->w, raster->h};
    AppClip shown = app_clip_intersect(box, clip);
    if (shown.w > 0 && shown.h > 0 &&
        !gpu_builder_glyph_image(builder, raster->mask, (float)shown.x,
                                 (float)shown.y, (float)shown.w, (float)shown.h,
                                 text->color, (float)(shown.x - box.x) / box.w,
                                 (float)(shown.y - box.y) / box.h,
                                 (float)(shown.x + shown.w - box.x) / box.w,
                                 (float)(shown.y + shown.h - box.y) / box.h)) {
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
          !gpu_builder_rect(builder, (float)line.x, (float)line.y,
                            (float)line.w, (float)line.h, 0, 0,
                            text->decoration_color, 0)) {
        return 0;
      }
    }
  }
  return 1;
}
