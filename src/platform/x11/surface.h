#ifndef ZIRAN_DESKTOP_SURFACE_H
#define ZIRAN_DESKTOP_SURFACE_H

/* Native pixel surfaces and shaped text shared by raster host providers.
 * Coordinates, colors, clips and drawing order belong to the portable caller.
 * This header adds no display connection or X11 dependency. */
#include <pango/pangocairo.h>
#include <stdint.h>

typedef struct {
  PangoLayout *layout;
  PangoFontDescription *font;
} ZrSurfaceText;

static inline cairo_surface_t *zr_surface_create(int width, int height, int opaque) {
  return cairo_image_surface_create(opaque ? CAIRO_FORMAT_RGB24 : CAIRO_FORMAT_ARGB32,
                                    width, height);
}

static inline void zr_surface_color(cairo_t *draw, uint32_t rgb, double alpha) {
  cairo_set_source_rgba(draw, (rgb >> 16) / 255.0, ((rgb >> 8) & 255) / 255.0,
                        (rgb & 255) / 255.0, alpha);
}

static inline void zr_surface_rect(cairo_t *draw, uint32_t rgb, double alpha, double x,
                                   double y, double width, double height) {
  zr_surface_color(draw, rgb, alpha);
  cairo_rectangle(draw, x, y, width, height);
  cairo_fill(draw);
}

static inline ZrSurfaceText zr_surface_text_create(cairo_t *draw) {
  ZrSurfaceText text = {pango_cairo_create_layout(draw), pango_font_description_new()};
  return text;
}

static inline void zr_surface_text_font(ZrSurfaceText *text, const char *family,
                                        double size, int weight, int italic) {
  pango_font_description_set_family(text->font, family);
  pango_font_description_set_absolute_size(text->font, size * PANGO_SCALE);
  pango_font_description_set_weight(text->font, (PangoWeight)weight);
  pango_font_description_set_style(text->font,
                                   italic ? PANGO_STYLE_ITALIC : PANGO_STYLE_NORMAL);
  pango_layout_set_font_description(text->layout, text->font);
}

static inline void zr_surface_text_features(ZrSurfaceText *text, const char *features) {
  PangoAttrList *attributes = pango_attr_list_new();
  pango_attr_list_insert(attributes, pango_attr_font_features_new(features));
  pango_layout_set_attributes(text->layout, attributes);
  pango_attr_list_unref(attributes);
}

static inline void zr_surface_text_show(cairo_t *draw, ZrSurfaceText *text, double x,
                                        double y, uint32_t rgb, double alpha) {
  zr_surface_color(draw, rgb, alpha);
  cairo_move_to(draw, x, y);
  pango_cairo_show_layout(draw, text->layout);
}

static inline void zr_surface_text_close(ZrSurfaceText *text) {
  pango_font_description_free(text->font);
  g_object_unref(text->layout);
}

/* The shared image-provider format: little-endian dimensions, straight RGBA. */
static inline void zr_surface_image_header(unsigned char *bytes, int width,
                                           int height) {
  for (int i = 0; i < 4; i++) {
    bytes[i] = (unsigned char)(width >> (i * 8));
    bytes[4 + i] = (unsigned char)(height >> (i * 8));
  }
}

static inline void zr_surface_image(cairo_surface_t *surface, unsigned char *bytes,
                                    int opaque) {
  int width = cairo_image_surface_get_width(surface);
  int height = cairo_image_surface_get_height(surface);
  int stride = cairo_image_surface_get_stride(surface);
  cairo_surface_flush(surface);
  zr_surface_image_header(bytes, width, height);
  const unsigned char *data = cairo_image_surface_get_data(surface);
  for (int row = 0; row < height; row++) {
    const uint32_t *source = (const uint32_t *)(data + (size_t)row * stride);
    unsigned char *target = bytes + 8 + (size_t)row * width * 4;
    for (int column = 0; column < width; column++, target += 4) {
      uint32_t pixel = source[column];
      unsigned alpha = opaque ? 255 : pixel >> 24;
      target[0] = alpha ? (((pixel >> 16) & 255) * 255 + alpha / 2) / alpha : 0;
      target[1] = alpha ? (((pixel >> 8) & 255) * 255 + alpha / 2) / alpha : 0;
      target[2] = alpha ? ((pixel & 255) * 255 + alpha / 2) / alpha : 0;
      target[3] = alpha;
    }
  }
}

#endif
