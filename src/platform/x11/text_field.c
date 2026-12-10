#include "text_field.h"
#include "../../ui/text_layout.h"
#include <limits.h>
#include <stdlib.h>
#include <math.h>

void x11_text_field_draw(Display *display, Window window, GC gc, cairo_t *draw,
                         X11TextFont *font, const XftColor *foreground,
                         const XftColor *selected_text, unsigned long background,
                         unsigned long selection, const AppEditor *editor) {
  int width = editor->w - editor->padding_left - editor->padding_right;
  int height = editor->h - editor->padding_top - editor->padding_bottom;
  if (width < 1) {
    width = 1;
  }
  if (height < 1) {
    height = 1;
  }
  int line_height = editor->line_height > 0 ? editor->line_height : font->height;
  int x = editor->x + editor->padding_left - editor->scroll;
  int y = editor->y + editor->padding_top;
  y += editor->multiline ? -editor->scroll_y : (height - font->height) / 2;
  AppClip area = {editor->x + editor->padding_left, editor->y + editor->padding_top,
                  width, height};
  if (editor->clipped) {
    area = app_clip_intersect(area, editor->clip);
  }
  if (area.w <= 0 || area.h <= 0) {
    return;
  }
  XRectangle clip = {area.x, area.y, (unsigned short)area.w, (unsigned short)area.h};
  XSetClipRectangles(display, gc, 0, 0, &clip, 1, Unsorted);
  cairo_save(draw);
  cairo_reset_clip(draw);
  cairo_rectangle(draw, clip.x, clip.y, clip.width, clip.height);
  cairo_clip(draw);
  if (*editor->text && style_background_alpha(editor->bg) == 255) {
    XSetForeground(display, gc, background);
    XFillRectangle(display, window, gc, clip.x, clip.y, clip.width, clip.height);
  }
  TextLayout layout;
  text_layout_init(&layout, editor->text, width, editor->multiline,
                   (TextFont){editor->font, editor->size, editor->weight,
                              editor->italic, editor->letter_spacing});
  if (!editor->multiline && layout.count) {
    x += app_editor_align_offset(
        editor->align, width,
        text_layout_width(&layout, layout.lines[0].start, layout.lines[0].end));
  }
  size_t low = editor->cursor < editor->anchor ? editor->cursor : editor->anchor;
  size_t high = editor->cursor > editor->anchor ? editor->cursor : editor->anchor;
  for (size_t i = 0; i < layout.count; i++) {
    TextLine line = layout.lines[i];
    int top = y + (int)i * line_height +
              (editor->multiline ? (line_height - font->height) / 2 : 0);
    if (top + font->height <= clip.y || top >= clip.y + clip.height) {
      continue;
    }
    size_t a = low > line.start ? low : line.start;
    size_t b = high < line.end ? high : line.end;
    int selected = high > line.start && low < line.next;
    if (selected) {
      if (a > line.end) {
        a = line.end;
      }
      if (b < a) {
        b = a;
      }
      int left = text_layout_width(&layout, line.start, a);
      int right = text_layout_width(&layout, line.start, b);
      if (high > line.end && line.next > line.end) {
        right += 3;
      }
      if (editor->selection_bg != STYLE_TRANSPARENT) {
        XSetForeground(display, gc, selection);
        XFillRectangle(display, window, gc, x + left, top, (unsigned)(right - left),
                       (unsigned)font->height);
      }
    }
    if (line.end - line.start > INT_MAX) {
      abort();
    }
    x11_text_draw(draw, font, foreground, x, top + font->ascent,
                  editor->text + line.start, line.end - line.start,
                  editor->letter_spacing);
    if (selected && b > a) {
      int left = text_layout_width(&layout, line.start, a);
      x11_text_draw(draw, font, selected_text, x + left, top + font->ascent,
                    editor->text + a, b - a, editor->letter_spacing);
    }
  }
  size_t row = text_layout_row(&layout, editor->cursor, editor->upstream);
  TextLine line = layout.lines[row];
  int caret = text_layout_width(&layout, line.start, editor->cursor);
  XSetForeground(display, gc, foreground->pixel);
  int top = y + (int)row * line_height +
            (editor->multiline ? (line_height - font->height) / 2 : 0);
  XDrawLine(display, window, gc, x + caret, top, x + caret, top + font->height - 1);
  text_layout_dispose(&layout);
  XSetClipMask(display, gc, None);
  cairo_restore(draw);
}
