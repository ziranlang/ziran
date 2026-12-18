#include "gpu_capture.h"
#include "../../ui/text_input.h"
#include "../font8x8.h"
#include <stdlib.h>
#include <string.h>

/* Slice-1 capture: text through the embedded public-domain 8x8 font scaled
 * in whole-pixel blocks, native chrome as flat fills with hairline borders.
 * Plain rectangles, borders, radii, gradients, CSS boxes and shadows never
 * reach the capture: the shared scene code rasterizes them itself. DirectWrite
 * glyphs, SVG, decoded images and 3D frames stay explicit slice-3/4/5 work;
 * capture_image rejects them rather than drawing nothing. */

enum { GLYPH = 8, BASELINE = 7 };

struct WindowsTextFont {
  int scale, ascent, descent;
};

static struct {
  WindowsTextFont *list;
  size_t used, capacity;
} fonts;

WindowsTextFont *windows_font(int family, int size, int weight, int italic) {
  (void)family;
  (void)weight;
  (void)italic;
  int scale = size <= 8 ? 1 : (size + 4) / 8;
  for (size_t i = 0; i < fonts.used; i++) {
    if (fonts.list[i].scale == scale) {
      return fonts.list + i;
    }
  }
  if (fonts.used == fonts.capacity) {
    size_t grown = fonts.capacity ? fonts.capacity * 2 : 8;
    WindowsTextFont *list = realloc(fonts.list, grown * sizeof *list);
    if (!list) {
      return NULL;
    }
    fonts.list = list;
    fonts.capacity = grown;
  }
  WindowsTextFont *font = fonts.list + fonts.used++;
  *font = (WindowsTextFont){.scale = scale,
                            .ascent = BASELINE * scale,
                            .descent = (GLYPH - BASELINE) * scale};
  return font;
}

int windows_text_width(WindowsTextFont *font, const char *text, size_t length,
                       float spacing) {
  (void)text;
  return length ? (int)(length * GLYPH * font->scale + (length - 1) * spacing + 0.5f)
                : 0;
}

int windows_text_height(WindowsTextFont *font) {
  return font->ascent + font->descent;
}

static int glyph_bit(unsigned char code, int row, int column) {
  return (font8x8_basic[code & 0x7f][row] >> column) & 1;
}

/* Rasterize the string into an alpha mask. Only the rectangle that survives
 * the clip is uploaded; the offset places it at the requested position. */
static int text_mask(WindowsTextFont *font, const char *text, size_t length,
                     float spacing, AppClip clip, GpuPixels *pixels, int *left,
                     int *top) {
  int width = windows_text_width(font, text, length, spacing);
  int height = font->ascent + font->descent;
  AppClip shown = app_clip_intersect((AppClip){0, 0, width, height}, clip);
  if (shown.w <= 0 || shown.h <= 0) {
    return 1;
  }
  unsigned char *mask = calloc((size_t)shown.w * shown.h, 1);
  if (!mask) {
    return 0;
  }
  for (size_t i = 0; i < length; i++) {
    int at = (int)(i * GLYPH * font->scale + i * spacing + 0.5f);
    for (int row = 0; row < GLYPH; row++) {
      for (int column = 0; column < GLYPH; column++) {
        if (!glyph_bit((unsigned char)text[i], row, column)) {
          continue;
        }
        int y0 = row * font->scale;
        int x0 = at + column * font->scale;
        for (int y = y0; y < y0 + font->scale; y++) {
          if (y < shown.y || y >= shown.y + shown.h) {
            continue;
          }
          int from = x0 < shown.x ? shown.x : x0;
          int to = x0 + font->scale < shown.x + shown.w ? x0 + font->scale
                                                        : shown.x + shown.w;
          for (int x = from; x < to; x++) {
            mask[(size_t)(y - shown.y) * shown.w + (x - shown.x)] = 0xff;
          }
        }
      }
    }
  }
  *pixels = (GpuPixels){mask, shown.w, shown.h, (size_t)shown.w, 1};
  *left = shown.x;
  *top = shown.y;
  return 1;
}

int windows_capture_text(void *user, GpuBuilder *builder, const AppText *text) {
  (void)user;
  if (!text->text) {
    return 0;
  }
  WindowsTextFont *font =
      windows_font(text->font, text->size, text->weight, text->italic);
  if (!font) {
    return 0;
  }
  char *masked = text->password ? text_input_mask(text->text) : NULL;
  const char *shown = text->password ? masked : text->text;
  if (!shown) {
    return 0;
  }
  AppClip clip = text->clip_w > 0
                     ? (AppClip){text->clip_x, text->clip_y, text->clip_w, text->clip_h}
                     : (AppClip){0, 0, 1 << 30, 1 << 30};
  GpuPixels pixels = {0};
  int left = 0, top = 0;
  int ok = text_mask(font, shown, strlen(shown), text->letter_spacing, clip, &pixels,
                     &left, &top);
  if (ok && pixels.width > 0 && pixels.height > 0) {
    ok = gpu_builder_glyph(builder, &pixels, (float)(text->x + left),
                           (float)(text->y + top), text->color);
  }
  free((void *)pixels.pixels);
  free(masked);
  if (!ok) {
    return 0;
  }
  static const unsigned kinds[] = {DECORATION_UNDERLINE, DECORATION_LINE_THROUGH};
  static const int offsets[] = {BASELINE + 1, BASELINE * 2 / 3};
  for (int i = 0; i < 2; ++i) {
    if (!(text->decoration & kinds[i])) {
      continue;
    }
    AppClip line = app_clip_intersect(
        (AppClip){text->x, text->y + offsets[i] * font->scale,
                  windows_text_width(font, shown, strlen(shown), text->letter_spacing),
                  font->scale},
        clip);
    if (line.w > 0 && line.h > 0 &&
        !gpu_builder_rect(builder, (float)line.x, (float)line.y, (float)line.w,
                          (float)line.h, 0, 0, text->decoration_color, 0)) {
      return 0;
    }
  }
  return 1;
}

/* Neutral light chrome until the slice-4 theme work reads the real system
 * colors; states only pick between the flat fill and its pressed tone. */
static unsigned long chrome_fill(AppAppearance appearance) {
  (void)appearance;
  return 0xffececec;
}

static int border(GpuBuilder *builder, int x, int y, int w, int h, int width,
                  unsigned long color) {
  if (width <= 0 || w <= 0 || h <= 0) {
    return 1;
  }
  return gpu_builder_rect(builder, (float)x, (float)y, (float)w, (float)width, 0, 0,
                          color, 0) &&
         gpu_builder_rect(builder, (float)x, (float)(y + h - width), (float)w,
                          (float)width, 0, 0, color, 0) &&
         gpu_builder_rect(builder, (float)x, (float)(y + width), (float)width,
                          (float)(h - 2 * width), 0, 0, color, 0) &&
         gpu_builder_rect(builder, (float)(x + w - width), (float)(y + width),
                          (float)width, (float)(h - 2 * width), 0, 0, color, 0);
}

/* Only native-appearance boxes arrive here: the scene code paints plain
 * rectangles, gradients and shadows itself. */
static int capture_box(void *user, GpuBuilder *builder, const AppRect *box) {
  (void)user;
  if (box->w <= 0 || box->h <= 0) {
    return 1;
  }
  unsigned long fill = box->color ? box->color : chrome_fill(box->appearance);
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

static int capture_editor(void *user, GpuBuilder *builder, const AppEditor *editor) {
  (void)user;
  if (editor->w <= 0 || editor->h <= 0) {
    return 1;
  }
  if (!gpu_builder_rect(builder, (float)editor->x, (float)editor->y, (float)editor->w,
                        (float)editor->h, 0, 0, editor->bg, 0) ||
      !border(builder, editor->x, editor->y, editor->w, editor->h, 1, 0xff8a8a8a)) {
    return 0;
  }
  /* Plain single-line content without runs, selection or caret until the
   * slice-3 text input work wires the real field renderer. */
  if (!editor->visible || !editor->text) {
    return 1;
  }
  int length = 0;
  while (editor->text[length] && editor->text[length] != '\n') {
    length++;
  }
  if (!length) {
    return 1;
  }
  WindowsTextFont *font =
      windows_font(editor->font, editor->size, editor->weight, editor->italic);
  if (!font) {
    return 0;
  }
  int width =
      windows_text_width(font, editor->text, (size_t)length, editor->letter_spacing);
  int left = editor->x + editor->padding_left +
             app_editor_align_offset(
                 editor->align,
                 editor->w - editor->padding_left - editor->padding_right, width);
  int top = editor->y + editor->padding_top +
            (editor->line_height > 0
                 ? (editor->line_height - font->ascent - font->descent) / 2
                 : 0);
  AppText text = {.text = (char *)editor->text,
                  .x = left,
                  .y = top,
                  .size = editor->size,
                  .font = editor->font,
                  .weight = (unsigned char)editor->weight,
                  .italic = (unsigned char)editor->italic,
                  .letter_spacing = editor->letter_spacing,
                  .color = editor->color,
                  .clip_x = editor->x,
                  .clip_y = editor->y,
                  .clip_w = editor->w,
                  .clip_h = editor->h};
  return windows_capture_text(user, builder, &text);
}

static int capture_image(void *user, GpuBuilder *builder, const AppImage *image) {
  (void)user;
  (void)builder;
  /* SVG, decoded rasters and 3D frames arrive with the later slices; fail
   * the capture rather than drawing nothing. */
  return image->w <= 0 || image->h <= 0;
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

static struct {
  GpuCapture capture;
  GpuRenderHost render;
} host;

const GpuCapture *windows_gpu_capture(void) {
  host.capture = (GpuCapture){.text = windows_capture_text,
                              .image = capture_image,
                              .box = capture_box,
                              .button = capture_button,
                              .editor = capture_editor,
                              .retain_three = retain_three,
                              .release_three = release_three};
  return &host.capture;
}

const GpuRenderHost *windows_gpu_render_host(void) {
  host.render = (GpuRenderHost){.three = draw_three};
  return &host.render;
}

void windows_gpu_render_close(void) {
}

void windows_capture_close(void) {
  free(fonts.list);
  fonts.list = NULL;
  fonts.used = fonts.capacity = 0;
}
