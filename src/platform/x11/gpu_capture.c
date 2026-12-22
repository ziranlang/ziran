#include "gpu_capture.h"
#include "appearance.h"
#include "images.h"
#include "scene3d.h"
#include "svg.h"
#include "gpu_text.h"
#include "text_field.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static struct {
  X11TextFont *(*font)(int, int, int, int);
  X11AppearanceDraw appearance;
  void *appearance_state;
  int (*svg)(cairo_t *, const AppImage *);
  int (*image)(GpuBuilder *, const AppImage *);
  void (*prune)(const App *);
  int (*prepare)(void);
  void (*close)(void);
  int (*descriptor)(void);
  int (*collect)(void);
  X11Three three;
  GpuCapture capture;
  GpuRenderHost render;
} host;

void x11_appearance_host(X11AppearanceDraw draw, void *state) {
  host.appearance = draw;
  host.appearance_state = state;
  x11_appearance_changed();
}

void x11_svg_host(int (*paint)(cairo_t *, const AppImage *)) {
  host.svg = paint;
}

void x11_scene3d_host(const X11Three *three) {
  host.three = *three;
}

void x11_image_host(int (*capture)(GpuBuilder *, const AppImage *),
                    void (*prune)(const App *), int (*prepare)(void),
                    void (*close)(void), int (*descriptor)(void),
                    int (*collect)(void)) {
  host.image = capture;
  host.prune = prune;
  host.prepare = prepare;
  host.close = close;
  host.descriptor = descriptor;
  host.collect = collect;
}

int x11_gpu_images_descriptor(void) {
  return host.descriptor ? host.descriptor() : -1;
}

int x11_gpu_images_collect(void) {
  return host.collect && host.collect();
}

void x11_gpu_images_prune(const App *app) {
  if (host.prune) {
    host.prune(app);
  }
}

int x11_gpu_images_prepare(void) {
  return host.prepare && host.prepare();
}

void x11_gpu_capture_close(void) {
  x11_gpu_controls_forget();
  x11_gpu_text_close();
  if (host.close) {
    host.close();
  }
  if (host.three.dispose) {
    host.three.dispose();
  }
}

int x11_gpu_capture_text(void *user, GpuBuilder *builder, const AppText *text) {
  (void)user;
  X11TextFont *font = host.font(text->font, text->size, text->weight, text->italic);
  return font && x11_gpu_text(builder, font, text);
}

static unsigned char *surface_pixels(cairo_surface_t *surface, GpuPixels *pixels) {
  cairo_surface_flush(surface);
  int width = cairo_image_surface_get_width(surface);
  int height = cairo_image_surface_get_height(surface);
  if (cairo_surface_status(surface) || width <= 0 || height <= 0) {
    return NULL;
  }
  size_t stride = (size_t)cairo_image_surface_get_stride(surface);
  const unsigned char *data = cairo_image_surface_get_data(surface);
  unsigned char *rgba = malloc((size_t)width * height * 4);
  if (!rgba) {
    return NULL;
  }
  for (int row = 0; row < height; ++row) {
    const uint32_t *source = (const uint32_t *)(data + row * stride);
    unsigned char *out = rgba + (size_t)row * width * 4;
    for (int column = 0; column < width; ++column) {
      uint32_t pixel = source[column];
      out[column * 4] = (unsigned char)(pixel >> 16);
      out[column * 4 + 1] = (unsigned char)(pixel >> 8);
      out[column * 4 + 2] = (unsigned char)pixel;
      out[column * 4 + 3] = (unsigned char)(pixel >> 24);
    }
  }
  *pixels = (GpuPixels){rgba, width, height, (size_t)width * 4, 0};
  return rgba;
}

static int surface_texture(GpuBuilder *builder, cairo_surface_t *surface, float x,
                           float y, float radius) {
  GpuPixels pixels;
  unsigned char *rgba = surface_pixels(surface, &pixels);
  int result = rgba && gpu_builder_texture(builder, &pixels, x, y, pixels.width,
                                           pixels.height, radius, 0xffffffff);
  free(rgba);
  return result;
}

/* A desktop control looks the same until the theme changes. */
typedef struct {
  GpuPixels pixels;
  unsigned char *rgba;
  AppAppearance appearance;
  unsigned long foreground;
  int has_foreground;
  unsigned used;
} NativeBox;

static struct {
  NativeBox box[48];
  unsigned clock;
} natives;

void x11_gpu_controls_forget(void) {
  for (size_t i = 0; i < sizeof natives.box / sizeof *natives.box; i++) {
    free(natives.box[i].rgba);
  }
  memset(&natives, 0, sizeof natives);
}

static NativeBox *find_native(int w, int h, AppAppearance appearance, int foreground) {
  NativeBox *oldest = natives.box;
  for (size_t i = 0; i < sizeof natives.box / sizeof *natives.box; i++) {
    NativeBox *box = &natives.box[i];
    if (box->rgba && box->pixels.width == w && box->pixels.height == h &&
        box->appearance.kind == appearance.kind &&
        box->appearance.state == appearance.state &&
        box->has_foreground >= foreground) {
      return box;
    }
    if (box->used < oldest->used) {
      oldest = box;
    }
  }
  free(oldest->rgba);
  *oldest = (NativeBox){.appearance = appearance, .has_foreground = foreground};
  return oldest;
}

static NativeBox *native_face(int w, int h, AppAppearance appearance,
                              unsigned long *foreground) {
  NativeBox *box = find_native(w, h, appearance, foreground != NULL);
  if (!box->rgba) {
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_t *cr = cairo_create(surface);
    if (foreground) {
      box->foreground = *foreground;
    }
    if (host.appearance &&
        host.appearance(host.appearance_state, cr, w, h, appearance,
                        foreground ? &box->foreground : NULL) &&
        !cairo_status(cr)) {
      box->rgba = surface_pixels(surface, &box->pixels);
    }
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
  }
  if (!box->rgba) {
    return NULL;
  }
  box->used = ++natives.clock;
  if (foreground) {
    *foreground = box->foreground;
  }
  return box;
}

static int native_box(GpuBuilder *builder, int x, int y, int w, int h,
                      AppAppearance appearance, unsigned long *foreground) {
  if (w <= 0 || h <= 0) {
    return 1;
  }
  const NativeBox *box = native_face(w, h, appearance, foreground);
  return box && gpu_builder_texture(builder, &box->pixels, x, y, w, h, 0, 0xffffffff);
}

/* The color doesn't depend on the size, so one small face answers for all. */
unsigned long x11_gpu_control_text(AppAppearance appearance, unsigned long color) {
  if (host.appearance) {
    native_face(64, 32, appearance, &color);
  }
  return color;
}

static int capture_box(void *user, GpuBuilder *builder, const AppRect *box) {
  (void)user;
  return native_box(builder, box->x, box->y, box->w, box->h, box->appearance, NULL);
}

static int capture_button(void *user, GpuBuilder *builder, const AppButton *button) {
  (void)user;
  unsigned long foreground = button->foreground;
  if (button->appearance.kind &&
      !native_box(builder, button->x, button->y, button->w, button->h,
                  button->appearance, &foreground)) {
    return 0;
  }
  if (!button->label) {
    return 1;
  }
  X11TextFont *font =
      host.font(button->font, button->size, button->weight, button->italic);
  if (!font) {
    return 0;
  }
  int width = x11_text_width(font, button->label, strlen(button->label),
                             button->letter_spacing);
  AppText label = {.text = button->label,
                   .x = button->x + (button->w - width) / 2,
                   .y = button->y + (button->h - font->ascent - font->descent) / 2,
                   .size = button->size,
                   .font = button->font,
                   .weight = button->weight,
                   .italic = button->italic,
                   .letter_spacing = button->letter_spacing,
                   .color = foreground};
  return x11_gpu_text(builder, font, &label);
}

static int capture_editor(void *user, GpuBuilder *builder, const AppEditor *editor) {
  (void)user;
  if (editor->w <= 0 || editor->h <= 0) {
    return 1;
  }
  X11TextFont *font =
      host.font(editor->font, editor->size, editor->weight, editor->italic);
  if (!font) {
    return 0;
  }
  cairo_surface_t *surface =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, editor->w, editor->h);
  cairo_t *cr = cairo_create(surface);
  cairo_translate(cr, -editor->x, -editor->y);
  XftColor selected = {
      .color = {(unsigned short)(((editor->selection_color >> 16) & 255) * 257),
                (unsigned short)(((editor->selection_color >> 8) & 255) * 257),
                (unsigned short)((editor->selection_color & 255) * 257), 65535}};
  x11_text_field_draw(cr, font, &selected, editor, host.font);
  int result =
      !cairo_status(cr) && surface_texture(builder, surface, editor->x, editor->y, 0);
  cairo_destroy(cr);
  cairo_surface_destroy(surface);
  return result;
}

static int capture_image(void *user, GpuBuilder *builder, const AppImage *image) {
  (void)user;
  if (image->w <= 0 || image->h <= 0) {
    return 1;
  }
  if (!image->svg) {
    return host.image && host.image(builder, image);
  }
  if (!host.svg) {
    return 0;
  }
  cairo_surface_t *surface =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, image->w, image->h);
  cairo_t *cr = cairo_create(surface);
  int result = host.svg(cr, image) && !cairo_status(cr) &&
               surface_texture(builder, surface, image->x, image->y, image->radius);
  cairo_destroy(cr);
  cairo_surface_destroy(surface);
  return result;
}

static void *retain_three(void *user, const AppImage *image) {
  (void)user;
  return host.three.retain ? host.three.retain(image) : NULL;
}

static void release_three(void *user, void *frame) {
  (void)user;
  host.three.release(frame);
}

static int draw_three(void *user, void *frame, unsigned framebuffer, int width,
                      int height) {
  (void)user;
  return host.three.draw && host.three.draw(frame, framebuffer, width, height);
}

const GpuCapture *x11_gpu_capture(X11TextFont *(*font)(int, int, int, int)) {
  host.font = font;
  host.capture = (GpuCapture){.text = x11_gpu_capture_text,
                              .image = capture_image,
                              .box = capture_box,
                              .button = capture_button,
                              .editor = capture_editor,
                              .retain_three = retain_three,
                              .release_three = release_three};
  return &host.capture;
}

const GpuRenderHost *x11_gpu_render_host(void) {
  host.render = (GpuRenderHost){.three = draw_three};
  return &host.render;
}

void x11_gpu_render_close(void) {
  if (host.three.close) {
    host.three.close();
  }
}
