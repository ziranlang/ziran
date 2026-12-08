/* Optional SVG painter: linked only by a host that opts into Cairo. */
#include <cairo/cairo-xlib.h>
#include <math.h>
#include "../../src/ui/svg.h"
#include "../../src/platform/x11/svg.h"

static void source(cairo_t *cr, uint32_t color) {
  cairo_set_source_rgba(cr, ((color >> 16) & 255) / 255.0, ((color >> 8) & 255) / 255.0,
                        (color & 255) / 255.0, (color >> 24) / 255.0);
}

static void draw(Display *display, Drawable window, const AppImage *image, int width,
                 int height, const AppClip *clip) {
  cairo_surface_t *surface = cairo_xlib_surface_create(
      display, window, DefaultVisual(display, DefaultScreen(display)), width, height);
  cairo_t *cr = cairo_create(surface);
  cairo_rectangle(cr, clip->x, clip->y, clip->w, clip->h);
  cairo_clip(cr);
  cairo_translate(cr, image->x, image->y);
  cairo_rectangle(cr, 0, 0, image->w, image->h);
  cairo_clip(cr);
  for (size_t i = 0; i < image->svg->count; i++) {
    const SvgPath *p = &image->svg->paths[i];
    cairo_new_path(cr);
    if (p->ellipse) {
      cairo_save(cr);
      cairo_translate(cr, p->points[0].x, p->points[0].y);
      cairo_scale(cr, p->points[1].x, p->points[1].y);
      cairo_arc(cr, 0, 0, 1, 0, 2 * 3.14159265358979323846);
      cairo_restore(cr);
      cairo_close_path(cr);
    } else {
      cairo_move_to(cr, p->points[0].x, p->points[0].y);
      for (size_t k = 1; k < p->count; k++) {
        if (p->points[k].move) {
          cairo_move_to(cr, p->points[k].x, p->points[k].y);
        } else {
          cairo_line_to(cr, p->points[k].x, p->points[k].y);
        }
      }
      if (p->closed) {
        cairo_close_path(cr);
      }
    }
    if (p->fill >> 24) {
      source(cr, p->fill);
      cairo_fill_preserve(cr);
    }
    if ((p->stroke >> 24) && p->stroke_width > 0) {
      source(cr, p->stroke);
      cairo_set_line_width(cr, p->stroke_width);
      cairo_set_miter_limit(cr, 4);
      cairo_set_line_cap(cr, p->cap == 1   ? CAIRO_LINE_CAP_ROUND
                             : p->cap == 2 ? CAIRO_LINE_CAP_SQUARE
                                           : CAIRO_LINE_CAP_BUTT);
      cairo_set_line_join(cr, p->join == 1   ? CAIRO_LINE_JOIN_ROUND
                              : p->join == 2 ? CAIRO_LINE_JOIN_BEVEL
                                             : CAIRO_LINE_JOIN_MITER);
      cairo_stroke(cr);
    }
  }
  cairo_destroy(cr);
  cairo_surface_destroy(surface);
}

void x11_svg_prepare(void) {
  x11_svg_host(draw);
}
