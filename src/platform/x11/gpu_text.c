#include "gpu_text.h"
#include "../gpu/decoration.h"
#include "../../ui/text_input.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* An image has at most 16384 pixels a side. */
enum {
  TEXT_SETS = 1024,
  TEXT_SLICES = 32,
  TEXT_WAYS = 4,
  TEXT_BYTES = 32 << 20,
  LINE_PIXELS = 12000
};

/* A mask holds device pixels. LEFT and TOP lead there from the start of the baseline;
 * WIDTH is the text's advance in layout units. COLORS has the emoji, if any. */
typedef struct {
  uint64_t hash, font, used;
  float spacing, scale;
  int password, left, top, w, h, width;
  GpuImage *mask, *colors;
  char *text;
} TextMask;

static struct {
  TextMask entries[TEXT_SETS][TEXT_WAYS];
  size_t bytes;
  uint64_t clock, checked[TEXT_SLICES];
  unsigned slice;
} cache;

static size_t text_bytes(const TextMask *entry) {
  size_t area = (size_t)entry->w * entry->h;
  return (entry->mask ? area : 0) + (entry->colors ? area * 4 : 0);
}

static void text_discard(TextMask *entry) {
  cache.bytes -= text_bytes(entry);
  gpu_image_release(entry->mask);
  gpu_image_release(entry->colors);
  free(entry->text);
  memset(entry, 0, sizeof *entry);
}

/* A changing field can fill thousands of otherwise cold slots. Check one
 * slice per completed capture and drop masks unused since its previous visit.
 * Each scene holds its own references, including scenes still being drawn. */
void x11_gpu_text_end_frame(void) {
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

void x11_gpu_text_close(void) {
  for (int set = 0; set < TEXT_SETS; set++) {
    for (int way = 0; way < TEXT_WAYS; way++) {
      text_discard(&cache.entries[set][way]);
    }
  }
  cache.clock = cache.slice = 0;
  memset(cache.checked, 0, sizeof cache.checked);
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

typedef struct {
  X11TextFont *font;
  const char *text;
  size_t length;
  float spacing, scale;
} Line;

static cairo_surface_t *line_draw(const Line *line, const TextMask *entry,
                                  cairo_format_t format, unsigned short ink) {
  cairo_surface_t *surface = cairo_image_surface_create(format, entry->w, entry->h);
  cairo_t *cr = cairo_create(surface);
  XftColor color = {.color = {ink, ink, ink, 65535}};
  cairo_translate(cr, -entry->left, -entry->top);
  cairo_scale(cr, line->scale, line->scale);
  x11_text_draw(cr, line->font, &color, 0, 0, line->text, line->length, line->spacing);
  int failed = cairo_status(cr);
  cairo_destroy(cr);
  cairo_surface_flush(surface);
  if (failed) {
    cairo_surface_destroy(surface);
    return NULL;
  }
  return surface;
}

static GpuImage *line_image(cairo_surface_t *surface, int mask) {
  GpuPixels pixels = {cairo_image_surface_get_data(surface),
                      cairo_image_surface_get_width(surface),
                      cairo_image_surface_get_height(surface),
                      (size_t)cairo_image_surface_get_stride(surface), mask};
  return gpu_image_create(&pixels);
}

/* A line with emoji. What differs between black and white ink is the coverage of the
 * text's own color; the rest keeps the colors it has. */
static int line_colored(const Line *line, TextMask *entry) {
  cairo_surface_t *black = line_draw(line, entry, CAIRO_FORMAT_ARGB32, 0);
  cairo_surface_t *white = line_draw(line, entry, CAIRO_FORMAT_ARGB32, 65535);
  cairo_surface_t *mask =
      cairo_image_surface_create(CAIRO_FORMAT_A8, entry->w, entry->h);
  unsigned char *coverage = cairo_image_surface_get_data(mask);
  if (black && white && coverage) {
    int stride = cairo_image_surface_get_stride(black);
    int across = cairo_image_surface_get_stride(mask);
    unsigned char *dark = cairo_image_surface_get_data(black);
    const unsigned char *light = cairo_image_surface_get_data(white);
    for (int y = 0; y < entry->h; y++) {
      for (int x = 0; x < entry->w; x++) {
        uint32_t with, without;
        memcpy(&with, light + (size_t)y * stride + x * 4, sizeof with);
        memcpy(&without, dark + (size_t)y * stride + x * 4, sizeof without);
        int covered = (int)(with >> 8 & 255) - (int)(without >> 8 & 255);
        int alpha = (int)(without >> 24) - covered;
        unsigned char *out = dark + (size_t)y * stride + x * 4;
        coverage[(size_t)y * across + x] = (unsigned char)covered;
        out[0] = (unsigned char)(without >> 16);
        out[1] = (unsigned char)(without >> 8);
        out[2] = (unsigned char)without;
        out[3] = (unsigned char)alpha;
      }
    }
    entry->mask = line_image(mask, GPU_MASK);
    entry->colors = line_image(black, GPU_COLOR);
  }
  cairo_surface_destroy(mask);
  cairo_surface_destroy(white);
  cairo_surface_destroy(black);
  return entry->mask && entry->colors;
}

static int line_masked(const Line *line, TextMask *entry) {
  cairo_surface_t *surface = line_draw(line, entry, CAIRO_FORMAT_A8, 65535);
  if (surface) {
    entry->mask = line_image(surface, GPU_MASK);
    cairo_surface_destroy(surface);
  }
  return entry->mask != NULL;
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
    Line line = {font, shown, length, spacing, scale};
    if (x11_text_colored(font, shown, length, spacing) ? !line_colored(&line, &entry)
                                                       : !line_masked(&line, &entry)) {
      gpu_image_release(entry.mask);
      gpu_image_release(entry.colors);
      free(entry.text);
      free(masked);
      return NULL;
    }
    if (cache.bytes + text_bytes(&entry) > TEXT_BYTES) {
      for (int s = 0; s < TEXT_SETS; s++) {
        for (int way = 0; way < TEXT_WAYS; way++) {
          text_discard(&cache.entries[s][way]);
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
    if (gpu_text_visible(raster->mask, text, scale, x, y, part)) {
      float left = x + part[0] / scale, top = y + part[1] / scale;
      float w = (part[2] - part[0]) / scale, h = (part[3] - part[1]) / scale;
      float u0 = part[0] / raster->w, v0 = part[1] / raster->h;
      float u1 = part[2] / raster->w, v1 = part[3] / raster->h;
      if ((raster->colors &&
           !gpu_builder_text_colors(builder, raster->colors, text->color, left, top, w,
                                    h, u0, v0, u1, v1)) ||
          !gpu_builder_glyph_image(builder, raster->mask, left, top, w, h, text->color,
                                   u0, v0, u1, v1)) {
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
