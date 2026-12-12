#include "gradient.h"
#include "../../ui/css/gradient.h"
#include <cairo/cairo-xlib.h>
#include <math.h>
#include <string.h>
#include "../../ui/css/border.h"

/* A solid CSS box depends only on its local geometry and colors. Keep the
 * exact antialiased raster when the viewport moves or clips a different part
 * of it. Gradient images have separate inputs and stay on the tile path. */
enum { BOX_COUNT = 32, BOX_PIXELS = 1024 * 768 };

typedef struct {
  int w, h;
  unsigned long color;
  CssBorderPaint paint;
  cairo_surface_t *surface;
  uint64_t used;
} BoxRaster;

static BoxRaster boxes[BOX_COUNT];
static uint64_t last_use;
static int cached_pixels;

static void discard_box(BoxRaster *box) {
  if (box->surface) {
    cached_pixels -= box->w * box->h;
    cairo_surface_destroy(box->surface);
    *box = (BoxRaster){0};
  }
}

void x11_gradient_close(void) {
  for (int i = 0; i < BOX_COUNT; i++) {
    discard_box(&boxes[i]);
  }
  last_use = 0;
}

static cairo_surface_t *solid_box(const AppRect *r) {
  BoxRaster *slot = boxes;
  for (int i = 0; i < BOX_COUNT; i++) {
    BoxRaster *box = &boxes[i];
    if (box->w == r->w && box->h == r->h && box->color == r->color &&
        !memcmp(&box->paint, &r->css_box, sizeof box->paint)) {
      box->used = ++last_use;
      return box->surface;
    }
    if (box->used < slot->used) {
      slot = box;
    }
  }
  discard_box(slot);
  int pixels = r->w * r->h;
  while (cached_pixels + pixels > BOX_PIXELS) {
    BoxRaster *oldest = NULL;
    for (int i = 0; i < BOX_COUNT; i++) {
      if (boxes[i].surface && (!oldest || boxes[i].used < oldest->used)) {
        oldest = &boxes[i];
      }
    }
    discard_box(oldest);
  }
  cairo_surface_t *image = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, r->w, r->h);
  if (cairo_surface_status(image) != CAIRO_STATUS_SUCCESS ||
      !css_border_raster(r, 0, 0, r->w, r->h,
                         (uint32_t *)cairo_image_surface_get_data(image),
                         cairo_image_surface_get_stride(image) / 4, 1)) {
    cairo_surface_destroy(image);
    return NULL;
  }
  cairo_surface_mark_dirty(image);
  *slot = (BoxRaster){r->w, r->h, r->color, r->css_box, image, ++last_use};
  cached_pixels += pixels;
  return image;
}

int x11_gradient_draw(Display *display, Drawable target, int width, int height,
                      const AppRect *rect, const AppClip *clip) {
  if (rect->w <= 0 || rect->h <= 0 || clip->w <= 0 || clip->h <= 0) {
    return 1;
  }
  CssGradientPaint paint;
  if (!rect->css_box.active &&
      !css_gradient_prepare(rect->background_gradient, rect->w, rect->h, &paint)) {
    return 0;
  }
  int left = rect->x > clip->x ? rect->x : clip->x;
  int top = rect->y > clip->y ? rect->y : clip->y;
  int right = rect->x + rect->w, bottom = rect->y + rect->h;
  if (right > clip->x + clip->w) {
    right = clip->x + clip->w;
  }
  if (bottom > clip->y + clip->h) {
    bottom = clip->y + clip->h;
  }
  if (right <= left || bottom <= top) {
    return 1;
  }
  cairo_surface_t *surface = cairo_xlib_surface_create(
      display, target, DefaultVisual(display, DefaultScreen(display)), width, height);
  cairo_t *cr = cairo_create(surface);
  cairo_rectangle(cr, left, top, right - left, bottom - top);
  cairo_clip(cr);
  if (!rect->css_box.active) {
    double radius = fmin(rect->radius, fmin(rect->w, rect->h) / 2.0);
    double x = rect->x, y = rect->y, w = rect->w, h = rect->h;
    const double pi = 3.14159265358979323846;
    cairo_new_path(cr);
    cairo_arc(cr, x + w - radius, y + radius, radius, -pi / 2, 0);
    cairo_arc(cr, x + w - radius, y + h - radius, radius, 0, pi / 2);
    cairo_arc(cr, x + radius, y + h - radius, radius, pi / 2, pi);
    cairo_arc(cr, x + radius, y + radius, radius, pi, 3 * pi / 2);
    cairo_close_path(cr);
    cairo_clip(cr);
  }
  if (rect->css_box.active && !rect->background_gradient && rect->w <= 4096 &&
      rect->h <= 4096 && rect->w * rect->h <= BOX_PIXELS / 2) {
    cairo_surface_t *image = solid_box(rect);
    if (!image) {
      cairo_destroy(cr);
      cairo_surface_destroy(surface);
      return 0;
    }
    cairo_set_source_surface(cr, image, rect->x, rect->y);
    cairo_paint(cr);
  } else {
    uint32_t pixels[64 * 64];
    for (int ty = top; ty < bottom; ty += 64) {
      for (int tx = left; tx < right; tx += 64) {
        unsigned tw = right - tx < 64 ? right - tx : 64;
        unsigned th = bottom - ty < 64 ? bottom - ty : 64;
        if (rect->css_box.active) {
          if (!css_border_raster(rect, tx - rect->x, ty - rect->y, tw, th, pixels, 64,
                                 1)) {
            cairo_destroy(cr);
            cairo_surface_destroy(surface);
            return 0;
          }
        } else {
          css_gradient_raster(&paint, tx - rect->x, ty - rect->y, tw, th, pixels, 64,
                              1);
        }
        cairo_surface_t *tile = cairo_image_surface_create_for_data(
            (unsigned char *)pixels, CAIRO_FORMAT_ARGB32, tw, th, 64 * 4);
        cairo_set_source_surface(cr, tile, tx, ty);
        cairo_rectangle(cr, tx, ty, tw, th);
        cairo_fill(cr);
        cairo_surface_destroy(tile);
      }
    }
  }
  int ok = cairo_status(cr) == CAIRO_STATUS_SUCCESS &&
           cairo_surface_status(surface) == CAIRO_STATUS_SUCCESS;
  cairo_destroy(cr);
  cairo_surface_destroy(surface);
  return ok;
}
