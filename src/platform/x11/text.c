#include "text.h"
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { TEXT_CACHE_SLOTS = 128, TEXT_CACHE_BYTES = 128 };

struct X11TextCache {
  PangoLayout *layout;
  size_t length;
  float spacing;
  char text[TEXT_CACHE_BYTES];
};

/* Pango uses the same Fontconfig matching and shaping as GTK. Reuse the
 * same shaped layout for measurement and paint when short text repeats. */
X11TextFont *x11_text_font_open(const char *families, int size, int weight,
                                int italic) {
  X11TextFont *font = calloc(1, sizeof *font);
  if (!font) {
    abort();
  }
  PangoFontMap *map = pango_cairo_font_map_get_default();
  PangoContext *context = pango_font_map_create_context(map);
  PangoFontDescription *description = pango_font_description_new();
  pango_font_description_set_family(description, families);
  pango_font_description_set_absolute_size(description, (double)size * PANGO_SCALE);
  pango_font_description_set_weight(description, weight);
  pango_font_description_set_style(description,
                                   italic ? PANGO_STYLE_ITALIC : PANGO_STYLE_NORMAL);
  pango_context_set_font_description(context, description);
  PangoFontMetrics *metrics = pango_context_get_metrics(
      context, description, pango_context_get_language(context));
  font->ascent = PANGO_PIXELS_CEIL(pango_font_metrics_get_ascent(metrics));
  font->descent = PANGO_PIXELS_CEIL(pango_font_metrics_get_descent(metrics));
  font->height = font->ascent + font->descent;
  font->layout = pango_layout_new(context);
  pango_layout_set_single_paragraph_mode(font->layout, TRUE);
  pango_font_metrics_unref(metrics);
  pango_font_description_free(description);
  g_object_unref(context);
  return font;
}

void x11_text_font_close(X11TextFont *font) {
  if (font) {
    if (font->cache) {
      for (size_t i = 0; i < TEXT_CACHE_SLOTS; i++) {
        if (font->cache[i].layout) {
          g_object_unref(font->cache[i].layout);
        }
      }
      free(font->cache);
    }
    g_object_unref(font->layout);
    free(font);
  }
}

static void set_spacing(PangoLayout *layout, float spacing) {
  PangoAttrList *attributes = pango_attr_list_new();
  if (spacing) {
    pango_attr_list_insert(
        attributes, pango_attr_letter_spacing_new((int)lroundf(spacing * PANGO_SCALE)));
  }
  pango_layout_set_attributes(layout, attributes);
  pango_attr_list_unref(attributes);
}

static PangoLayout *prepare(X11TextFont *font, const char *text, size_t length,
                            float spacing) {
  if (length > INT_MAX || !isfinite(spacing) ||
      fabs((double)spacing * PANGO_SCALE) > INT_MAX) {
    abort();
  }
  if (length >= TEXT_CACHE_BYTES) {
    if (font->spacing != spacing) {
      set_spacing(font->layout, spacing);
      font->spacing = spacing;
    }
    pango_layout_set_text(font->layout, text, (int)length);
    return font->layout;
  }
  if (!font->cache) {
    font->cache = calloc(TEXT_CACHE_SLOTS, sizeof *font->cache);
    if (!font->cache) {
      abort();
    }
  }
  uint32_t hash = 2166136261u ^ (uint32_t)lroundf(spacing * PANGO_SCALE);
  for (size_t i = 0; i < length; i++) {
    hash = (hash ^ (unsigned char)text[i]) * 16777619u;
  }
  X11TextCache *entry = &font->cache[hash % TEXT_CACHE_SLOTS];
  if (entry->layout && entry->length == length && entry->spacing == spacing &&
      !memcmp(entry->text, text, length)) {
    return entry->layout;
  }
  if (!entry->layout) {
    entry->layout = pango_layout_new(pango_layout_get_context(font->layout));
    pango_layout_set_single_paragraph_mode(entry->layout, TRUE);
  }
  if (entry->spacing != spacing) {
    set_spacing(entry->layout, spacing);
    entry->spacing = spacing;
  }
  memcpy(entry->text, text, length);
  entry->length = length;
  pango_layout_set_text(entry->layout, text, (int)length);
  return entry->layout;
}

int x11_text_width(X11TextFont *font, const char *text, size_t length, float spacing) {
  int width;
  pango_layout_get_pixel_size(prepare(font, text, length, spacing), &width, NULL);
  return width;
}

void x11_text_draw(cairo_t *draw, X11TextFont *font, const XftColor *color, int x,
                   int baseline, const char *text, size_t length, float spacing) {
  PangoLayout *layout = prepare(font, text, length, spacing);
  cairo_surface_t *surface = cairo_get_target(draw);
  cairo_surface_mark_dirty(surface);
  cairo_save(draw);
  cairo_set_source_rgba(draw, color->color.red / 65535.0, color->color.green / 65535.0,
                        color->color.blue / 65535.0, color->color.alpha / 65535.0);
  cairo_move_to(draw, x,
                baseline - pango_layout_get_baseline(layout) / (double)PANGO_SCALE);
  pango_cairo_show_layout(draw, layout);
  cairo_restore(draw);
  cairo_surface_flush(surface);
}
