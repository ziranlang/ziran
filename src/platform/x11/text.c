#include "text.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>

/* Pango uses the same Fontconfig matching and shaping as GTK. One layout is
 * reused per cached CSS font, so measuring and painting select identical runs. */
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
    g_object_unref(font->layout);
    free(font);
  }
}

static void prepare(X11TextFont *font, const char *text, size_t length, float spacing) {
  if (length > INT_MAX || !isfinite(spacing) ||
      fabs((double)spacing * PANGO_SCALE) > INT_MAX) {
    abort();
  }
  if (font->spacing != spacing) {
    PangoAttrList *attributes = pango_attr_list_new();
    if (spacing) {
      pango_attr_list_insert(attributes, pango_attr_letter_spacing_new(
                                             (int)lroundf(spacing * PANGO_SCALE)));
    }
    pango_layout_set_attributes(font->layout, attributes);
    pango_attr_list_unref(attributes);
    font->spacing = spacing;
  }
  pango_layout_set_text(font->layout, text, (int)length);
}

int x11_text_width(X11TextFont *font, const char *text, size_t length, float spacing) {
  int width;
  prepare(font, text, length, spacing);
  pango_layout_get_pixel_size(font->layout, &width, NULL);
  return width;
}

void x11_text_draw(cairo_t *draw, X11TextFont *font, const XftColor *color, int x,
                   int baseline, const char *text, size_t length, float spacing) {
  prepare(font, text, length, spacing);
  cairo_surface_t *surface = cairo_get_target(draw);
  cairo_surface_mark_dirty(surface);
  cairo_save(draw);
  cairo_set_source_rgba(draw, color->color.red / 65535.0, color->color.green / 65535.0,
                        color->color.blue / 65535.0, color->color.alpha / 65535.0);
  cairo_move_to(draw, x,
                baseline -
                    pango_layout_get_baseline(font->layout) / (double)PANGO_SCALE);
  pango_cairo_show_layout(draw, font->layout);
  cairo_restore(draw);
  cairo_surface_flush(surface);
}
