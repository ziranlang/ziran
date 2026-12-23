#include "gpu_capture.h"
#include "appearance.h"
#include "images.h"
#include "scene3d.h"
#include "svg.h"
#include "gpu_text.h"
#include "text_field.h"
#include "../../ui/svg.h"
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

int x11_gpu_capture_text(void *user, GpuBuilder *builder, const AppText *text) {
  (void)user;
  X11TextFont *font = host.font(text->font, text->size, text->weight, text->italic);
  return font && x11_gpu_text(builder, font, text, host.capture.scale);
}

float x11_gpu_scale(void) {
  return host.capture.scale > 0 ? host.capture.scale : 1;
}

int x11_gpu_capture_window(float scale, int width, int height) {
  GpuCapture *capture = &host.capture;
  /* At 100 % the scene has the window's size already. */
  width = scale == 1 ? 0 : width;
  height = scale == 1 ? 0 : height;
  if (capture->scale != scale) {
    x11_gpu_controls_forget();
  }
  int changed = capture->scale != scale || capture->output_width != width ||
                capture->output_height != height;
  capture->scale = scale;
  capture->output_width = width;
  capture->output_height = height;
  return changed;
}

/* Where a box lands on the display and its pixels there. At 100 % it stays where the
 * layout put it. */
static void display_box(const GpuBuilder *builder, float box[4], int *width,
                        int *height) {
  if (x11_gpu_scale() == 1) {
    *width = (int)box[2];
    *height = (int)box[3];
  } else {
    gpu_builder_snap(builder, box, width, height);
  }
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

static int surface_texture(GpuBuilder *builder, cairo_surface_t *surface,
                           const float at[4], float radius) {
  GpuPixels pixels;
  unsigned char *rgba = surface_pixels(surface, &pixels);
  int result = rgba && gpu_builder_texture(builder, &pixels, at[0], at[1], at[2], at[3],
                                           radius, 0xffffffff);
  free(rgba);
  return result;
}

static GpuImage *surface_image(cairo_surface_t *surface) {
  GpuPixels pixels;
  unsigned char *rgba = surface_pixels(surface, &pixels);
  GpuImage *image = rgba ? gpu_image_create(&pixels) : NULL;
  free(rgba);
  return image;
}

/* A drawn icon, kept while its paths and size stay the same. The scene reuses its
 * memory, so an icon is found by content and never by address. */
typedef struct {
  SvgPath *paths; /* their points follow in the same allocation */
  size_t count;
  GpuImage *image;
  unsigned used;
} Icon;

enum { ICONS = 64, ICON_EDGE = 256 };

static struct {
  Icon icon[ICONS];
  unsigned clock;
} icons;

static void icon_drop(Icon *icon) {
  gpu_image_release(icon->image);
  free(icon->paths);
  *icon = (Icon){0};
}

static int icon_matches(const Icon *icon, const AppImage *image, int width,
                        int height) {
  const SvgImage *svg = image->svg;
  if (!icon->image || icon->count != svg->count ||
      gpu_image_width(icon->image) != width ||
      gpu_image_height(icon->image) != height) {
    return 0;
  }
  for (size_t i = 0; i < svg->count; i++) {
    const SvgPath *a = &icon->paths[i], *b = &svg->paths[i];
    if (a->count != b->count || a->fill != b->fill || a->stroke != b->stroke ||
        a->stroke_width != b->stroke_width || a->closed != b->closed ||
        a->ellipse != b->ellipse || a->cap != b->cap || a->join != b->join ||
        (a->count && memcmp(a->points, b->points, a->count * sizeof *a->points))) {
      return 0;
    }
  }
  return 1;
}

static SvgPath *paths_copy(const SvgImage *svg) {
  size_t points = 0;
  for (size_t i = 0; i < svg->count; i++) {
    points += svg->paths[i].count;
  }
  SvgPath *paths = malloc(svg->count * sizeof *paths + points * sizeof(SvgPoint) + 1);
  SvgPoint *next = paths ? (SvgPoint *)(paths + svg->count) : NULL;
  for (size_t i = 0; paths && i < svg->count; i++) {
    paths[i] = svg->paths[i];
    paths[i].points = next;
    if (paths[i].count) {
      memcpy(next, svg->paths[i].points, paths[i].count * sizeof *next);
    }
    next += paths[i].count;
  }
  return paths;
}

static Icon *icon_find(const AppImage *image, int width, int height) {
  Icon *oldest = icons.icon;
  for (size_t i = 0; i < ICONS; i++) {
    Icon *icon = &icons.icon[i];
    if (icon_matches(icon, image, width, height)) {
      return icon;
    }
    if (icon->used < oldest->used) {
      oldest = icon;
    }
  }
  icon_drop(oldest);
  return oldest;
}

void x11_gpu_capture_close(void) {
  x11_gpu_controls_forget();
  for (size_t i = 0; i < ICONS; i++) {
    icon_drop(&icons.icon[i]);
  }
  x11_gpu_text_close();
  if (host.close) {
    host.close();
  }
  if (host.three.dispose) {
    host.three.dispose();
  }
}

/* A desktop control looks the same until the theme changes. */
typedef struct {
  GpuImage *image;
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
    gpu_image_release(natives.box[i].image);
  }
  memset(&natives, 0, sizeof natives);
}

static NativeBox *find_native(int w, int h, AppAppearance appearance, int foreground) {
  NativeBox *oldest = natives.box;
  for (size_t i = 0; i < sizeof natives.box / sizeof *natives.box; i++) {
    NativeBox *box = &natives.box[i];
    if (box->image && gpu_image_width(box->image) == w &&
        gpu_image_height(box->image) == h && box->appearance.kind == appearance.kind &&
        box->appearance.state == appearance.state &&
        box->has_foreground >= foreground) {
      return box;
    }
    if (box->used < oldest->used) {
      oldest = box;
    }
  }
  gpu_image_release(oldest->image);
  *oldest = (NativeBox){.appearance = appearance, .has_foreground = foreground};
  return oldest;
}

static NativeBox *native_face(int w, int h, AppAppearance appearance,
                              unsigned long *foreground) {
  NativeBox *box = find_native(w, h, appearance, foreground != NULL);
  if (!box->image) {
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_t *cr = cairo_create(surface);
    /* As GTK itself does: its lines and corners grow only by whole factors. */
    float whole = floorf(x11_gpu_scale());
    int across = (int)lroundf(w / whole), down = (int)lroundf(h / whole);
    if (whole > 1 && across && down) {
      cairo_scale(cr, (double)w / across, (double)h / down);
    } else {
      across = w;
      down = h;
    }
    if (foreground) {
      box->foreground = *foreground;
    }
    if (host.appearance &&
        host.appearance(host.appearance_state, cr, across, down, appearance,
                        foreground ? &box->foreground : NULL) &&
        !cairo_status(cr)) {
      box->image = surface_image(surface);
    }
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
  }
  if (!box->image) {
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
  float at[] = {x, y, w, h};
  int width, height;
  display_box(builder, at, &width, &height);
  const NativeBox *box = native_face(width, height, appearance, foreground);
  return box && gpu_builder_image(builder, box->image, at[0], at[1], at[2], at[3], 0,
                                  0xffffffff, 0, 0, 1, 1);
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
  return x11_gpu_text(builder, font, &label, host.capture.scale);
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
  float at[] = {editor->x, editor->y, editor->w, editor->h};
  int width, height;
  display_box(builder, at, &width, &height);
  cairo_surface_t *surface =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
  cairo_t *cr = cairo_create(surface);
  float scale = x11_gpu_scale();
  cairo_scale(cr, scale, scale);
  cairo_translate(cr, -at[0], -at[1]);
  XftColor selected = {
      .color = {(unsigned short)(((editor->selection_color >> 16) & 255) * 257),
                (unsigned short)(((editor->selection_color >> 8) & 255) * 257),
                (unsigned short)((editor->selection_color & 255) * 257), 65535}};
  x11_text_field_draw(cr, font, &selected, editor, host.font, scale);
  int result = !cairo_status(cr) && surface_texture(builder, surface, at, 0);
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
  int small = image->w <= ICON_EDGE && image->h <= ICON_EDGE;
  float at[] = {image->x, image->y, image->w, image->h};
  int width, height;
  display_box(builder, at, &width, &height);
  Icon *icon = small ? icon_find(image, width, height) : NULL;
  int result = icon && icon->image;
  if (!result) {
    cairo_surface_t *surface =
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
    cairo_t *cr = cairo_create(surface);
    cairo_scale(cr, x11_gpu_scale(), x11_gpu_scale());
    result = host.svg(cr, image) && !cairo_status(cr);
    if (result && icon) {
      icon->count = image->svg->count;
      icon->paths = paths_copy(image->svg);
      icon->image = icon->paths ? surface_image(surface) : NULL;
      result = icon->image != NULL;
    } else if (result) {
      result = surface_texture(builder, surface, at, image->radius);
    }
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
  }
  if (!result || !icon) {
    return result;
  }
  icon->used = ++icons.clock;
  return gpu_builder_image(builder, icon->image, at[0], at[1], at[2], at[3],
                           image->radius, 0xffffffff, 0, 0, 1, 1);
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
  host.capture.text = x11_gpu_capture_text;
  host.capture.image = capture_image;
  host.capture.box = capture_box;
  host.capture.button = capture_button;
  host.capture.editor = capture_editor;
  host.capture.retain_three = retain_three;
  host.capture.release_three = release_three;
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
