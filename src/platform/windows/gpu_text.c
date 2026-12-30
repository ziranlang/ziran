#include "gpu_text.h"
#include "../gpu/decoration.h"
#include "../../ui/text_input.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* The glyph-mask cache, the X11 provider's layout: 1024 sets of 4 ways,
 * a byte budget that flushes whole, masks unused for a while retired a slice
 * per capture, and DirectWrite masks uploaded
 * once and drawn with clip-derived UV sub-rects. A mask holds device pixels,
 * so its place and its clip are whole ones too: anything else would smear the
 * coverage of neighboring stripes. */

/* A screen of 3840 x 2160 pixels full of text takes 33 MB. */
enum { TEXT_SETS = 1024, TEXT_SLICES = 32, TEXT_WAYS = 4, TEXT_BYTES = 64 << 20 };

/* An image has at most 16384 pixels a side. */
enum { LINE_PIXELS = 12000 };

typedef struct {
  uint64_t hash, font, used;
  float spacing, scale;
  int password, kind, left, top, w, h, width;
  GpuImage *mask, *colors; /* the text's own color, and emoji */
  char *text;
} TextMask;

static struct {
  TextMask entries[TEXT_SETS][TEXT_WAYS];
  size_t bytes;
  uint64_t clock, checked[TEXT_SLICES];
  unsigned slice;
} cache;

static size_t text_bytes(const TextMask *entry) {
  return (size_t)entry->w * entry->h * 4 *
         ((entry->mask != NULL) + (entry->colors != NULL));
}

static void text_discard(TextMask *entry) {
  cache.bytes -= text_bytes(entry);
  gpu_image_release(entry->mask);
  gpu_image_release(entry->colors);
  free(entry->text);
  memset(entry, 0, sizeof *entry);
}

/* A changing label (a counter, a clock) leaves one dead mask per value. Check one
 * slice per completed capture and drop masks unused since its previous visit.
 * Each scene holds its own references, including scenes still being drawn. */
void windows_gpu_text_end_frame(void) {
  unsigned slice = cache.slice;
  unsigned first = slice * TEXT_SETS / TEXT_SLICES;
  unsigned end = (slice + 1) * TEXT_SETS / TEXT_SLICES;
  for (unsigned set = first; set < end; set++) {
    for (int way = 0; way < TEXT_WAYS; way++) {
      TextMask *entry = &cache.entries[set][way];
      if (entry->text && entry->used <= cache.checked[slice]) {
        text_discard(entry);
      }
    }
  }
  cache.checked[slice] = cache.clock;
  cache.slice = (slice + 1) % TEXT_SLICES;
}

void windows_gpu_text_close(void) {
  for (int set = 0; set < TEXT_SETS; set++) {
    for (int way = 0; way < TEXT_WAYS; way++) {
      text_discard(&cache.entries[set][way]);
    }
  }
  cache.clock = cache.slice = 0;
  memset(cache.checked, 0, sizeof cache.checked);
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
  GpuPixels pixels = {0}, colors = {0};
  int left = 0, top = 0;
  if (!windows_text_mask(font, shown, length, spacing, scale, kind, &pixels, &colors,
                         &left, &top)) {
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
    free((void *)colors.pixels);
    free(masked);
    return NULL;
  }
  if (pixels.pixels) {
    int colored = colors.pixels != NULL;
    entry.mask = gpu_image_create(&pixels);
    entry.colors = colored ? gpu_image_create(&colors) : NULL;
    free((void *)pixels.pixels);
    free((void *)colors.pixels);
    pixels.pixels = colors.pixels = NULL;
    if (!entry.mask || (colored && !entry.colors)) {
      gpu_image_release(entry.mask);
      gpu_image_release(entry.colors);
      free(entry.text);
      free(masked);
      return NULL;
    }
    if (cache.bytes + text_bytes(&entry) > TEXT_BYTES) {
      for (int set = 0; set < TEXT_SETS; set++) {
        for (int way = 0; way < TEXT_WAYS; way++) {
          text_discard(&cache.entries[set][way]);
        }
      }
    }
    cache.bytes += text_bytes(&entry);
  }
  free(masked);
  entry.used = ++cache.clock;
  *slot = entry;
  return slot;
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
    if (gpu_text_visible(raster->mask, text, scale, x, y, part)) {
      float left = x + part[0] / scale, top = y + part[1] / scale;
      float w = (part[2] - part[0]) / scale, h = (part[3] - part[1]) / scale;
      float u0 = part[0] / raster->w, v0 = part[1] / raster->h;
      float u1 = part[2] / raster->w, v1 = part[3] / raster->h;
      if ((raster->colors &&
           !gpu_builder_text_colors(builder, raster->colors, text->color, left, top, w,
                                    h, u0, v0, u1, v1)) ||
          !gpu_builder_text_image(builder, raster->mask, left, top, w, h, text->color,
                                  windows_text_contrast(font, kind, text->color), u0,
                                  v0, u1, v1)) {
        return 0;
      }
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
      if (text->decoration & DECORATION_STYLES) {
        if (!gpu_decoration_line(builder, text, (float)y[i], (float)raster->width)) {
          return 0;
        }
        continue;
      }
      AppClip line =
          app_clip_intersect((AppClip){text->x, y[i], raster->width, 1}, clip);
      if (line.w > 0 && line.h > 0 &&
          !gpu_builder_line(builder, (float)line.x, (float)line.y, (float)line.w,
                            (float)line.h, text->decoration_color)) {
        return 0;
      }
    }
  }
  return 1;
}
