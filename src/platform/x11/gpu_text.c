#include "gpu_text.h"
#include "../../ui/text_input.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* An image has at most 16384 pixels a side. */
enum { TEXT_SETS = 1024, TEXT_WAYS = 4, TEXT_BYTES = 32 << 20, LINE_PIXELS = 12000 };

/* A mask holds device pixels. LEFT and TOP lead there from the start of the baseline;
 * WIDTH is the text's advance in layout units. */
typedef struct {
  uint64_t hash, font, used;
  float spacing, scale;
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

void x11_gpu_text_close(void) {
  for (int set = 0; set < TEXT_SETS; set++) {
    for (int way = 0; way < TEXT_WAYS; way++) {
      text_discard(&cache.entries[set][way]);
    }
  }
  cache.clock = 0;
}

static uint64_t text_hash(const X11TextFont *font, const char *value, float spacing,
                          int password, float scale) {
  uint64_t hash = 1469598103934665603ull ^ font->cache_id;
  uint32_t bits;
  memcpy(&bits, &spacing, sizeof bits);
  hash = (hash ^ bits) * 1099511628211ull;
  hash = (hash ^ (unsigned)password) * 1099511628211ull;
  memcpy(&bits, &scale, sizeof bits);
  hash = (hash ^ bits) * 1099511628211ull;
  for (const unsigned char *p = (const unsigned char *)value; *p; p++) {
    hash = (hash ^ *p) * 1099511628211ull;
  }
  return hash;
}

static TextMask *text_raster(X11TextFont *font, const char *value, float spacing,
                             int password, float scale) {
  uint64_t hash = text_hash(font, value, spacing, password, scale);
  TextMask *set = cache.entries[hash % TEXT_SETS], *slot = &set[0];
  for (int way = 0; way < TEXT_WAYS; way++) {
    TextMask *entry = &set[way];
    if (entry->text && entry->hash == hash && entry->font == font->cache_id &&
        entry->spacing == spacing && entry->password == password &&
        entry->scale == scale && !strcmp(entry->text, value)) {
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
                    .scale = scale,
                    .password = password,
                    .left = (int)floorf(left * scale) - 1,
                    .top = (int)floorf((ink.y - baseline) * scale) - 1,
                    .width = width};
  entry.w = (int)ceilf(right * scale) + 1 - entry.left;
  entry.h = (int)ceilf((ink.y + ink.height - baseline) * scale) + 1 - entry.top;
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
    cairo_translate(cr, -entry.left, -entry.top);
    cairo_scale(cr, scale, scale);
    x11_text_draw(cr, font, &white, 0, 0, shown, length, spacing);
    cairo_surface_flush(surface);
    if (!cairo_status(cr)) {
      GpuPixels pixels = {cairo_image_surface_get_data(surface), entry.w, entry.h,
                          (size_t)cairo_image_surface_get_stride(surface), 1};
      entry.mask = gpu_image_create(&pixels);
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

/* Where to divide a line that is wider than an image can be, or 0. */
static size_t text_half(X11TextFont *font, const AppText *text, float scale) {
  size_t length = strlen(text->text), half = length / 2;
  if (scale == 1 || text->password || length * font->height * scale <= LINE_PIXELS ||
      x11_text_width(font, text->text, length, text->letter_spacing) * scale <=
          LINE_PIXELS) {
    return 0;
  }
  while (half && (text->text[half] & 0xc0) == 0x80) {
    half--; /* never inside a character */
  }
  return half;
}

static int text_halves(GpuBuilder *builder, X11TextFont *font, const AppText *text,
                       size_t half, float scale) {
  AppText part = *text;
  part.text = strndup(text->text, half);
  if (!part.text) {
    return 0;
  }
  int ok = x11_gpu_text(builder, font, &part, scale);
  part.x += x11_text_width(font, part.text, half, text->letter_spacing);
  free(part.text);
  part.text = text->text + half;
  return ok && x11_gpu_text(builder, font, &part, scale);
}

int x11_gpu_text(GpuBuilder *builder, X11TextFont *font, const AppText *text,
                 float scale) {
  if (!text->text) {
    return 0;
  }
  size_t half = text_half(font, text, scale);
  if (half) {
    return text_halves(builder, font, text, half, scale);
  }
  TextMask *raster =
      text_raster(font, text->text, text->letter_spacing, text->password, scale);
  if (!raster) {
    return 0;
  }
  AppClip clip = {0, 0, 1 << 30, 1 << 30};
  if (text->clip_w > 0) {
    clip = (AppClip){text->clip_x, text->clip_y, text->clip_w, text->clip_h};
  }
  if (raster->mask) {
    float x = (float)text->x, y = (float)(text->y + font->ascent), part[4];
    if (scale != 1) {
      gpu_builder_align(builder, &x, &y);
    }
    x += raster->left / scale;
    y += raster->top / scale;
    if (gpu_text_visible(raster->mask, text, scale, x, y, part) &&
        !gpu_builder_glyph_image(builder, raster->mask, x + part[0] / scale,
                                 y + part[1] / scale, (part[2] - part[0]) / scale,
                                 (part[3] - part[1]) / scale, text->color,
                                 part[0] / raster->w, part[1] / raster->h,
                                 part[2] / raster->w, part[3] / raster->h)) {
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
          !(scale == 1 ? gpu_builder_rect(builder, line.x, line.y, line.w, line.h, 0, 0,
                                          text->decoration_color, 0)
                       : gpu_builder_line(builder, line.x, line.y, line.w, line.h,
                                          text->decoration_color))) {
        return 0;
      }
    }
  }
  return 1;
}
