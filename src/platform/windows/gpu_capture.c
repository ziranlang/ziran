#include "gpu_capture.h"
#include "fonts.h"
#include "gpu_text.h"
#include "images.h"
#include "../../ui/css/css.h"
#include "../../ui/text_layout.h"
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
  float scale = host.capture.scale;
  return windows_gpu_line(builder, x, y, w, width, color, scale) &&
         windows_gpu_line(builder, x, y + h - width, w, width, color, scale) &&
         windows_gpu_line(builder, x, y + width, width, h - 2 * width, color, scale) &&
         windows_gpu_line(builder, x + w - width, y + width, width, h - 2 * width,
                          color, scale);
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
      int underline = top + font->ascent + font->descent / 2 + 1;
      ok = windows_gpu_line(builder, x + left, underline, right - left, 1,
                            editor->color, host.capture.scale);
    }
  }
  if (ok && layout.count) {
    size_t row = text_layout_row(&layout, editor->cursor, editor->upstream);
    TextLine line = layout.lines[row];
    int caret = text_layout_width(&layout, line.start, editor->cursor);
    int top = y + (int)row * line_height +
              (editor->multiline ? (line_height - font_height) / 2 : 0);
    ok = windows_gpu_line(builder, x + caret, top, 1, font_height, editor->color,
                          host.capture.scale);
  }
  text_layout_dispose(&layout);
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
