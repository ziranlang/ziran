#include "gradient.h"
#include "../../ui/masks.h"
#include <stdlib.h>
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

static cairo_surface_t *gradient_surface(const AppRect *rect) {
  if (rect->w <= 0 || rect->h <= 0 || rect->w > 16384 || rect->h > 16384 ||
      (long long)rect->w * rect->h > 16 * 1024 * 1024) {
    return NULL;
  }
  if (rect->css_box.active && !rect->background_gradient && rect->w <= 4096 &&
      rect->h <= 4096 && rect->w * rect->h <= BOX_PIXELS / 2) {
    cairo_surface_t *cached = solid_box(rect);
    return cached ? cairo_surface_reference(cached) : NULL;
  }
  CssGradientPaint paint;
  if (!rect->css_box.active &&
      !css_gradient_prepare(rect->background_gradient, rect->w, rect->h, &paint)) {
    return NULL;
  }
  cairo_surface_t *image =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, rect->w, rect->h);
  if (cairo_surface_status(image) != CAIRO_STATUS_SUCCESS) {
    cairo_surface_destroy(image);
    return NULL;
  }
  cairo_surface_flush(image);
  uint32_t *pixels = (uint32_t *)cairo_image_surface_get_data(image);
  unsigned stride = (unsigned)cairo_image_surface_get_stride(image) / 4;
  for (int ty = 0; ty < rect->h; ty += 64) {
    for (int tx = 0; tx < rect->w; tx += 64) {
      unsigned tw = rect->w - tx < 64 ? rect->w - tx : 64;
      unsigned th = rect->h - ty < 64 ? rect->h - ty : 64;
      uint32_t *tile = pixels + (size_t)ty * stride + tx;
      if (rect->css_box.active) {
        if (!css_border_raster(rect, tx, ty, tw, th, tile, stride, 1)) {
          cairo_surface_destroy(image);
          return NULL;
        }
      } else {
        css_gradient_raster(&paint, tx, ty, tw, th, tile, stride, 1);
      }
    }
  }
  cairo_surface_mark_dirty(image);
  return image;
}

void x11_round_path(cairo_t *cr, double x, double y, double w, double h,
                    double radius) {
  if (radius <= 0) {
    cairo_rectangle(cr, x, y, w, h);
    return;
  }
  radius = fmin(radius, fmin(w, h) / 2);
  const double pi = 3.14159265358979323846;
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + w - radius, y + radius, radius, -pi / 2, 0);
  cairo_arc(cr, x + w - radius, y + h - radius, radius, 0, pi / 2);
  cairo_arc(cr, x + radius, y + h - radius, radius, pi / 2, pi);
  cairo_arc(cr, x + radius, y + radius, radius, pi, 3 * pi / 2);
  cairo_close_path(cr);
}

static void color(cairo_t *cr, unsigned long rgb, unsigned alpha) {
  cairo_set_source_rgba(cr, ((rgb >> 16) & 255) / 255.0, ((rgb >> 8) & 255) / 255.0,
                        (rgb & 255) / 255.0, alpha / 255.0);
}

/* Simple outlines are paths in local units. Rasterize complex CSS paints once
 * across the whole box so filtering never samples a transparent tile seam. */
int x11_transformed_box(cairo_t *cr, const AppRect *r) {
  if (r->w <= 0 || r->h <= 0) {
    return 1;
  }
  for (int i = r->shadows.count - 1; i >= 0; i--) {
    const BoxShadow *shadow = &r->shadows.layers[i];
    int w, h;
    unsigned char *mask =
        ui_mask_shadow(r->w, r->h, r->radius, shadow, UI_MASK_SAMPLES_4, &w, &h);
    if (!mask) {
      return 0;
    }
    cairo_surface_t *alpha = cairo_image_surface_create(CAIRO_FORMAT_A8, w, h);
    if (cairo_surface_status(alpha) != CAIRO_STATUS_SUCCESS) {
      free(mask);
      cairo_surface_destroy(alpha);
      return 0;
    }
    unsigned char *data = cairo_image_surface_get_data(alpha);
    int stride = cairo_image_surface_get_stride(alpha);
    for (int row = 0; row < h; row++) {
      memcpy(data + row * stride, mask + row * w, w);
    }
    free(mask);
    cairo_surface_mark_dirty(alpha);
    color(cr, shadow->color, shadow->color >> 24);
    cairo_mask_surface(cr, alpha, r->x + shadow->x - (w - r->w) / 2,
                       r->y + shadow->y - (h - r->h) / 2);
    cairo_surface_destroy(alpha);
  }
  if (!r->css_box.active && r->color != STYLE_TRANSPARENT) {
    x11_round_path(cr, r->x, r->y, r->w, r->h, r->radius);
    color(cr, r->color, style_background_alpha(r->color));
    cairo_fill(cr);
  }
  if (r->css_box.active || r->background_gradient) {
    cairo_surface_t *image = gradient_surface(r);
    if (!image) {
      return 0;
    }
    cairo_set_source_surface(cr, image, r->x, r->y);
    cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
    x11_round_path(cr, r->x, r->y, r->w, r->h, r->css_box.active ? 0 : r->radius);
    cairo_fill(cr);
    cairo_surface_destroy(image);
  }
  if (!r->css_box.active && r->border) {
    int line = r->border;
    x11_round_path(cr, r->x, r->y, r->w, r->h, r->radius);
    if (2 * line < r->w && 2 * line < r->h) {
      x11_round_path(cr, r->x + line, r->y + line, r->w - 2 * line, r->h - 2 * line,
                     r->radius - line);
    }
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
    color(cr, r->border_color, style_background_alpha(r->border_color));
    cairo_fill(cr);
  }
  return cairo_status(cr) == CAIRO_STATUS_SUCCESS;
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
    x11_round_path(cr, rect->x, rect->y, rect->w, rect->h, rect->radius);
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
