/* Xlib expects one native long per CARDINAL, including on LP64 hosts. */
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <cairo.h>
#include <glib.h>
#include <stdint.h>

static void publish_icon(Display *display, Window window, cairo_surface_t *source) {
  const int sizes[] = {16, 32, 48, 64, 128};
  unsigned long pixels[16 * 16 + 32 * 32 + 48 * 48 + 64 * 64 + 128 * 128 + 10];
  int used = 0;
  int width = cairo_image_surface_get_width(source);
  int height = cairo_image_surface_get_height(source);
  for (size_t i = 0; i < G_N_ELEMENTS(sizes); i++) {
    int n = sizes[i];
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, n, n);
    cairo_t *cr = cairo_create(surface);
    double scale = (double)n / MAX(width, height);
    cairo_translate(cr, (n - width * scale) / 2, (n - height * scale) / 2);
    cairo_scale(cr, scale, scale);
    cairo_set_source_surface(cr, source, 0, 0);
    /* BEST takes ten times as long for a large icon, before the window shows,
     * and is no closer to an exact reduction. */
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
    cairo_paint(cr);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
      cairo_surface_destroy(surface);
      return;
    }
    pixels[used++] = n;
    pixels[used++] = n;
    unsigned char *data = cairo_image_surface_get_data(surface);
    for (int y = 0; y < n; y++) {
      uint32_t *row = (uint32_t *)(data + y * cairo_image_surface_get_stride(surface));
      for (int x = 0; x < n; x++) {
        uint32_t pixel = row[x], alpha = pixel >> 24;
        /* EWMH uses straight alpha, Cairo uses premultiplied channels. */
        if (alpha && alpha != 255) {
          uint32_t rgb = 0;
          for (int shift = 0; shift <= 16; shift += 8) {
            rgb |= ((((pixel >> shift) & 255) * 255 + alpha / 2) / alpha) << shift;
          }
          pixel = (alpha << 24) | rgb;
        }
        pixels[used++] = pixel;
      }
    }
    cairo_surface_destroy(surface);
  }
  XChangeProperty(display, window, XInternAtom(display, "_NET_WM_ICON", False),
                  XA_CARDINAL, 32, PropModeReplace, (unsigned char *)pixels, used);
}
