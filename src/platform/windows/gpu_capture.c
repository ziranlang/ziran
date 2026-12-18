#include "gpu_capture.h"
#include "../../ui/text_input.h"
#include "../../ui/text_layout.h"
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

/* One styled span of the field: the substring carries its own run font,
 * color and decoration because the atlas keys on them. */
static int editor_span(void *user, GpuBuilder *builder, const AppEditor *editor,
                       const TextRun *run, size_t start, size_t end, int x, int y,
                       unsigned long color) {
  char *text = malloc(end - start + 1);
  if (!text) {
    return 0;
  }
  memcpy(text, editor->text + start, end - start);
  text[end - start] = 0;
  AppText t = {.text = text,
               .x = x,
               .y = y,
               .size = run->font.size,
               .font = run->font.font,
               .weight = (unsigned char)run->font.weight,
               .italic = (unsigned char)run->font.italic,
               .letter_spacing = run->font.spacing,
               .color = color,
               .decoration = (unsigned char)(run->decoration & 3),
               .decoration_color = color};
  int ok = windows_capture_text(user, builder, &t);
  free(text);
  return ok;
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
  if (!editor->visible || !editor->text) {
    return 1;
  }
  int width = editor->w - editor->padding_left - editor->padding_right;
  int height = editor->h - editor->padding_top - editor->padding_bottom;
  width = width < 1 ? 1 : width;
  height = height < 1 ? 1 : height;
  WindowsTextFont *font =
      windows_font(editor->font, editor->size, editor->weight, editor->italic);
  if (!font) {
    return 0;
  }
  int font_height = font->ascent + font->descent;
  int line_height = editor->line_height > 0 ? editor->line_height : font_height;
  int x = editor->x + editor->padding_left - editor->scroll;
  int y = editor->y + editor->padding_top +
          (editor->multiline ? -editor->scroll_y : (height - font_height) / 2);
  AppClip area = {editor->x + editor->padding_left, editor->y + editor->padding_top,
                  width, height};
  if (editor->clipped) {
    area = app_clip_intersect(area, editor->clip);
  }
  if (area.w <= 0 || area.h <= 0) {
    return 1;
  }
  if (!gpu_builder_push(builder, editor->transformed ? editor->transform : NULL,
                        &area)) {
    return 0;
  }
  int ok =
      !*editor->text || style_background_alpha(editor->bg) != 255 ||
      gpu_builder_rect(builder, area.x, area.y, area.w, area.h, 0, 0, editor->bg, 0);
  TextLayout layout;
  text_layout_init_runs(&layout, editor->text, width, editor->multiline,
                        (TextFont){editor->font, editor->size, editor->weight,
                                   editor->italic, editor->letter_spacing},
                        editor->runs, editor->run_count);
  if (!editor->multiline && layout.count) {
    x += app_editor_align_offset(
        editor->align, width,
        text_layout_width(&layout, layout.lines[0].start, layout.lines[0].end));
  }
  size_t low = editor->cursor < editor->anchor ? editor->cursor : editor->anchor;
  size_t high = editor->cursor > editor->anchor ? editor->cursor : editor->anchor;
  for (size_t i = 0; ok && i < layout.count; i++) {
    TextLine line = layout.lines[i];
    int top = y + (int)i * line_height +
              (editor->multiline ? (line_height - font_height) / 2 : 0);
    if (top + font_height <= area.y || top >= area.y + area.h) {
      continue;
    }
    if (high > line.start && low < line.next &&
        editor->selection_bg != STYLE_TRANSPARENT) {
      size_t a = low > line.start ? low : line.start;
      size_t z = high < line.end ? high : line.end;
      a = a > line.end ? line.end : a;
      z = z < a ? a : z;
      int left = text_layout_width(&layout, line.start, a);
      int right = text_layout_width(&layout, line.start, z);
      if (high > line.end && line.next > line.end) {
        right += 3;
      }
      ok = gpu_builder_rect(builder, x + left, top, right - left, font_height, 0, 0,
                            editor->selection_bg, 0);
    }
    for (size_t at = line.start; ok && at < line.end;) {
      size_t index = text_layout_run(&layout, at);
      TextRun run = index < editor->run_count
                        ? editor->runs[index]
                        : (TextRun){line.end,
                                    {editor->font, editor->size, editor->weight,
                                     editor->italic, editor->letter_spacing},
                                    editor->color,
                                    0,
                                    0};
      size_t end = run.end < line.end ? run.end : line.end;
      end = at < low && end > low ? low : end;
      end = at < high && end > high ? high : end;
      unsigned long ink = at >= low && at < high ? editor->selection_color : run.color;
      ok = editor_span(user, builder, editor, &run, at, end,
                       x + text_layout_width(&layout, line.start, at), top, ink);
      at = end;
    }
  }
  if (ok && editor->comp_start != editor->comp_end && layout.count) {
    /* The input-method composition underlines like an explicit decoration,
     * inside the line that holds its start. */
    size_t row = text_layout_row(&layout, editor->comp_start, 0);
    TextLine line = layout.lines[row];
    size_t a = editor->comp_start < line.start ? line.start : editor->comp_start;
    size_t z = editor->comp_end < line.next ? editor->comp_end : line.next;
    if (z > line.end) {
      z = line.end;
    }
    if (z > a) {
      int left = text_layout_width(&layout, line.start, a);
      int right = text_layout_width(&layout, line.start, z);
      int top = y + (int)row * line_height +
                (editor->multiline ? (line_height - font_height) / 2 : 0);
      ok = gpu_builder_rect(builder, x + left, top + (BASELINE + 1) * font->scale,
                            right - left, font->scale, 0, 0, editor->color, 0);
    }
  }
  if (ok && layout.count) {
    size_t row = text_layout_row(&layout, editor->cursor, editor->upstream);
    TextLine line = layout.lines[row];
    int caret = text_layout_width(&layout, line.start, editor->cursor);
    int top = y + (int)row * line_height +
              (editor->multiline ? (line_height - font_height) / 2 : 0);
    ok = gpu_builder_rect(builder, x + caret, top, 1, font_height, 0, 0, editor->color,
                          0);
  }
  text_layout_dispose(&layout);
  gpu_builder_pop(builder);
  return ok;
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
