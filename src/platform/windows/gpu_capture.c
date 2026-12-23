#include "gpu_capture.h"
#include "fonts.h"
#include "gpu_text.h"
#include "images.h"
#include "../../ui/css/css.h"
#include "../../ui/text_field.h"
#include <stdlib.h>
#include <string.h>

/* Slice-4 capture: text through DirectWrite glyph masks (fonts.c resolves
 * the stacks and rasterizes coverage, gpu_text.c caches and draws the masks), native
 * chrome as flat fills with hairline borders. Plain rectangles, borders, radii,
 * gradients, CSS boxes and shadows never reach the capture: the shared scene code
 * rasterizes them itself. Images decode through WIC and SVG rasters through a Direct2D
 * software target (images.c); 3D frames stay explicit later-slice work. */

static struct {
  GpuCapture capture;
  GpuRenderHost render;
} host;

int windows_capture_text(void *user, GpuBuilder *builder, const AppText *text) {
  (void)user;
  if (!text->text) {
    return 0;
  }
  WindowsTextFont *font =
      windows_font(text->font, text->size, text->weight, text->italic);
  return font ? windows_gpu_text(builder, font, text, host.capture.scale) : 0;
}

/* Neutral light chrome until the slice-4 theme work reads the real system
 * colors. The text color belongs to it, whatever the page's own color is. */
static unsigned long chrome_fill(AppAppearance appearance) {
  return appearance.kind == AppNativeEntry ? 0xffffffff : 0xffececec;
}

static unsigned long chrome_text(AppAppearance appearance, unsigned long color) {
  (void)color;
  return appearance.state & CSS_DISABLED ? 0x6d6d6d : 0;
}

static int border(GpuBuilder *builder, int x, int y, int w, int h, int width,
                  unsigned long color) {
  if (width <= 0 || w <= 0 || h <= 0) {
    return 1;
  }
  return gpu_builder_line(builder, x, y, w, width, color) &&
         gpu_builder_line(builder, x, y + h - width, w, width, color) &&
         gpu_builder_line(builder, x, y + width, width, h - 2 * width, color) &&
         gpu_builder_line(builder, x + w - width, y + width, width, h - 2 * width,
                          color);
}

/* Only native-appearance boxes arrive here: the scene code paints plain
 * rectangles, gradients and shadows itself. */
static int capture_box(void *user, GpuBuilder *builder, const AppRect *box) {
  (void)user;
  if (box->w <= 0 || box->h <= 0) {
    return 1;
  }
  int field =
      box->appearance.kind == AppNativeEntry || box->appearance.kind == AppNativeSelect;
  unsigned long fill = field || !box->color ? chrome_fill(box->appearance) : box->color;
  unsigned long edge = box->border ? box->border_color : 0xffb4b4b4;
  return gpu_builder_rect(builder, (float)box->x, (float)box->y, (float)box->w,
                          (float)box->h, 0, 0, fill, 0) &&
         border(builder, box->x, box->y, box->w, box->h, 1, edge);
}

static int capture_button(void *user, GpuBuilder *builder, const AppButton *button) {
  (void)user;
  if (button->w <= 0 || button->h <= 0) {
    return 1;
  }
  if (button->appearance.kind &&
      (!gpu_builder_rect(builder, (float)button->x, (float)button->y, (float)button->w,
                         (float)button->h, 0, 0, chrome_fill(button->appearance), 0) ||
       !border(builder, button->x, button->y, button->w, button->h, 1, 0xffb4b4b4))) {
    return 0;
  }
  if (!button->label) {
    return 1;
  }
  WindowsTextFont *font =
      windows_font(button->font, button->size, button->weight, button->italic);
  if (!font) {
    return 0;
  }
  int width = windows_text_width(font, button->label, strlen(button->label),
                                 button->letter_spacing);
  AppText label = {.text = button->label,
                   .x = button->x + (button->w - width) / 2,
                   .y = button->y + (button->h - font->ascent - font->descent) / 2,
                   .size = button->size,
                   .font = button->font,
                   .weight = button->weight,
                   .italic = button->italic,
                   .letter_spacing = button->letter_spacing,
                   .color = button->foreground};
  return windows_capture_text(user, builder, &label);
}

typedef struct {
  void *user;
  GpuBuilder *builder;
} Canvas;

static int canvas_fill(void *context, int x, int y, int w, int h, unsigned long color) {
  const Canvas *canvas = context;
  return gpu_builder_rect(canvas->builder, x, y, w, h, 0, 0, color, 0);
}

static int canvas_line(void *context, int x, int y, int w, int h, unsigned long color) {
  const Canvas *canvas = context;
  return gpu_builder_line(canvas->builder, x, y, w, h, color);
}

static int canvas_text(void *context, const AppText *text, int width) {
  const Canvas *canvas = context;
  (void)width;
  return windows_capture_text(canvas->user, canvas->builder, text);
}

static int capture_editor(void *user, GpuBuilder *builder, const AppEditor *editor) {
  if (editor->w <= 0 || editor->h <= 0) {
    return 1;
  }
  if (!gpu_builder_rect(builder, (float)editor->x, (float)editor->y, (float)editor->w,
                        (float)editor->h, 0, 0, editor->bg, 0) ||
      !border(builder, editor->x, editor->y, editor->w, editor->h, 1, 0xff8a8a8a)) {
    return 0;
  }
  AppClip area;
  if (!editor->visible || !editor->text || !text_field_area(editor, &area)) {
    return 1;
  }
  WindowsTextFont *font =
      windows_font(editor->font, editor->size, editor->weight, editor->italic);
  if (!font || !gpu_builder_push(
                   builder, editor->transformed ? editor->transform : NULL, &area)) {
    return 0;
  }
  Canvas canvas = {user, builder};
  const TextFieldPainter painter = {.font_height = font->ascent + font->descent,
                                    .underline = font->ascent + font->descent / 2 + 1,
                                    .fill = canvas_fill,
                                    .line = canvas_line,
                                    .text = canvas_text};
  const int ok = text_field_paint(editor, &painter, &canvas);
  gpu_builder_pop(builder);
  return ok;
}

static int capture_image(void *user, GpuBuilder *builder, const AppImage *image) {
  return windows_capture_image(user, builder, image, host.capture.scale);
}

static void *retain_three(void *user, const AppImage *image) {
  (void)user;
  (void)image;
  return NULL;
}

static void release_three(void *user, void *frame) {
  (void)user;
  (void)frame;
}

static int draw_three(void *user, void *frame, unsigned framebuffer, int width,
                      int height) {
  (void)user;
  (void)frame;
  (void)framebuffer;
  (void)width;
  (void)height;
  return 0;
}

const GpuCapture *windows_gpu_capture(void) {
  app_theme_text = chrome_text;
  host.capture.text = windows_capture_text;
  host.capture.image = capture_image;
  host.capture.box = capture_box;
  host.capture.button = capture_button;
  host.capture.editor = capture_editor;
  host.capture.retain_three = retain_three;
  host.capture.release_three = release_three;
  return &host.capture;
}

int windows_capture_window(float scale, int width, int height, HMONITOR monitor) {
  GpuCapture *capture = &host.capture;
  int text = windows_text_settings(monitor);
  if (text < 0) {
    return -1;
  }
  if (text) {
    windows_gpu_text_close();
    memcpy(capture->text_gamma, windows_text_gamma(), sizeof capture->text_gamma);
  }
  int changed = text || capture->scale != scale || capture->output_width != width ||
                capture->output_height != height;
  capture->scale = scale;
  capture->output_width = width;
  capture->output_height = height;
  return changed;
}

const GpuRenderHost *windows_gpu_render_host(void) {
  host.render = (GpuRenderHost){.three = draw_three, .text_kinds = 1};
  return &host.render;
}

void windows_gpu_render_close(void) {
}

void windows_capture_close(void) {
  windows_gpu_text_close();
  windows_fonts_close();
  windows_images_close();
}
