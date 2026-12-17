#include "gpu_text.h"
#include "../../ui/text_input.h"
#include <stdlib.h>
#include <string.h>

enum { TEXT_SETS = 1024, TEXT_WAYS = 4, TEXT_BYTES = 32 << 20, GLYPH_TILE = 1000 };

typedef struct {
  uint64_t hash, font, used;
  float spacing;
  int password, left, top, w, h, width;
  unsigned char *mask;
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
  free(entry->mask);
  free(entry->text);
  memset(entry, 0, sizeof *entry);
}

void x11_gpu_text_close(void) {
  for (int set = 0; set < TEXT_SETS; set++) {
    for (int way = 0; way < TEXT_WAYS; way++) {
      text_discard(&cache.entries[set][way]);
    }
  }
  cache.clock = 0;
}

static uint64_t text_hash(const X11TextFont *font, const char *value, float spacing,
                          int password) {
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

static TextMask *text_raster(X11TextFont *font, const char *value, float spacing,
                             int password) {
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
  int width = x11_text_width(font, shown, length, spacing);
  PangoLayout *layout = x11_text_layout(font, shown, length, spacing);
  PangoRectangle ink;
  pango_layout_get_pixel_extents(layout, &ink, NULL);
  int left = ink.x < 0 ? ink.x : 0;
  int right = ink.x + ink.width > width ? ink.x + ink.width : width;
  int baseline = PANGO_PIXELS(pango_layout_get_baseline(layout));
  TextMask entry = {.hash = hash,
                    .font = font->cache_id,
                    .spacing = spacing,
                    .password = password,
                    .left = left - 1,
                    .top = ink.y + font->ascent - baseline - 1,
                    .w = right - left + 2,
                    .h = ink.height + 2,
                    .width = width};
  entry.text = strdup(value);
  if (!entry.text) {
    free(masked);
    return NULL;
  }
  if (length && entry.w > 0 && entry.h > 0) {
    cairo_surface_t *surface =
        cairo_image_surface_create(CAIRO_FORMAT_A8, entry.w, entry.h);
    cairo_t *cr = cairo_create(surface);
    XftColor white = {.color = {65535, 65535, 65535, 65535}};
    x11_text_draw(cr, font, &white, -entry.left, font->ascent - entry.top, shown,
                  length, spacing);
    cairo_surface_flush(surface);
    entry.mask = !cairo_status(cr) ? malloc((size_t)entry.w * entry.h) : NULL;
    if (entry.mask) {
      const unsigned char *data = cairo_image_surface_get_data(surface);
      int stride = cairo_image_surface_get_stride(surface);
      for (int row = 0; row < entry.h; row++) {
        memcpy(entry.mask + (size_t)row * entry.w, data + (size_t)row * stride,
               (size_t)entry.w);
      }
    }
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    if (!entry.mask) {
      free(entry.text);
      free(masked);
      return NULL;
    }
    if (cache.bytes + (size_t)entry.w * entry.h > TEXT_BYTES) {
      for (int s = 0; s < TEXT_SETS; s++) {
        for (int way = 0; way < TEXT_WAYS; way++) {
          text_discard(&cache.entries[s][way]);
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

int x11_gpu_text(GpuBuilder *builder, X11TextFont *font, const AppText *text) {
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
    for (int y = 0; y < shown.h; y += GLYPH_TILE) {
      for (int x = 0; x < shown.w; x += GLYPH_TILE) {
        int column = shown.x - box.x + x, row = shown.y - box.y + y;
        GpuPixels tile = {raster->mask + (size_t)row * raster->w + column,
                          shown.w - x < GLYPH_TILE ? shown.w - x : GLYPH_TILE,
                          shown.h - y < GLYPH_TILE ? shown.h - y : GLYPH_TILE,
                          (size_t)raster->w, 1};
        if (!gpu_builder_glyph(builder, &tile, shown.x + x, shown.y + y, text->color)) {
          return 0;
        }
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
      AppClip line =
          app_clip_intersect((AppClip){text->x, y[i], raster->width, 1}, clip);
      if (line.w > 0 && line.h > 0 &&
          !gpu_builder_rect(builder, line.x, line.y, line.w, line.h, 0, 0,
                            text->decoration_color, 0)) {
        return 0;
      }
    }
  }
  return 1;
}
