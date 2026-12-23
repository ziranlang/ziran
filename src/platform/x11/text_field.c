#include "text_field.h"
#include "../../ui/text_layout.h"
#include <limits.h>
#include <stdlib.h>
#include <math.h>

typedef struct {
  double x, y;
} Place;

/* A place moved onto whole device pixels, unless the field is turned or resized. */
static Place place(cairo_t *draw, double x, double y, float scale) {
  cairo_matrix_t m;
  cairo_get_matrix(draw, &m);
  if (scale != 1 && !m.xy && !m.yx && fabs(m.xx - scale) < .001 &&
      fabs(m.yy - scale) < .001) {
    cairo_user_to_device(draw, &x, &y);
    x = round(x);
    y = round(y);
    cairo_device_to_user(draw, &x, &y);
  }
  return (Place){x, y};
}

/* W and H of at least one device pixel. */
static void box(cairo_t *draw, int x, int y, int w, int h, float scale) {
  Place from = place(draw, x, y, scale), to = place(draw, x + w, y + h, scale);
  double least = scale == 1 ? 0 : 1 / scale;
  double across = to.x - from.x, down = to.y - from.y;
  cairo_rectangle(draw, from.x, from.y, w > 0 && across < least ? least : across,
                  h > 0 && down < least ? least : down);
}

static void fill(cairo_t *draw, unsigned long color, int x, int y, int w, int h,
                 float scale) {
  cairo_set_source_rgb(draw, ((color >> 16) & 255) / 255.0,
                       ((color >> 8) & 255) / 255.0, (color & 255) / 255.0);
  box(draw, x, y, w, h, scale);
  cairo_fill(draw);
}

void x11_text_field_draw(cairo_t *draw, X11TextFont *font,
                         const XftColor *selected_text, const AppEditor *editor,
                         X11TextFont *(*resolve)(int, int, int, int), float scale) {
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
  cairo_save(draw);
  if (editor->transformed) {
    const float *m = editor->transform;
    cairo_matrix_t matrix = {m[0], m[1], m[2], m[3], m[4], m[5]};
    cairo_transform(draw, &matrix);
  }
  box(draw, area.x, area.y, area.w, area.h, scale);
  cairo_clip(draw);
  if (*editor->text && style_background_alpha(editor->bg) == 255) {
    fill(draw, editor->bg, area.x, area.y, area.w, area.h, scale);
  }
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
  for (size_t i = 0; i < layout.count; i++) {
    TextLine line = layout.lines[i];
    int top = y + (int)i * line_height +
              (editor->multiline ? (line_height - font->height) / 2 : 0);
    if (top + font->height <= area.y || top >= area.y + area.h) {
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
        fill(draw, editor->selection_bg, x + left, top, right - left, font->height,
             scale);
      }
    }
    if (line.end - line.start > INT_MAX) {
      abort();
    }
    for (size_t at = line.start; at < line.end;) {
      size_t run_index = text_layout_run(&layout, at);
      TextRun run = run_index < editor->run_count
                        ? editor->runs[run_index]
                        : (TextRun){line.end,
                                    {editor->font, editor->size, editor->weight,
                                     editor->italic, editor->letter_spacing},
                                    editor->color,
                                    0,
                                    0};
      size_t end = run.end < line.end ? run.end : line.end;
      if (at < low && end > low) {
        end = low;
      }
      if (at < high && end > high) {
        end = high;
      }
      X11TextFont *face =
          resolve(run.font.font, run.font.size, run.font.weight, run.font.italic);
      XftColor tint = {.color = {(unsigned short)(((run.color >> 16) & 255) * 257),
                                 (unsigned short)(((run.color >> 8) & 255) * 257),
                                 (unsigned short)((run.color & 255) * 257), 65535}};
      const XftColor *ink = at >= low && at < high ? selected_text : &tint;
      int left = x + text_layout_width(&layout, line.start, at);
      int span_width = text_layout_width(&layout, at, end);
      Place start = place(draw, left, top + face->ascent, scale);
      x11_text_draw(draw, face, ink, start.x, start.y, editor->text + at, end - at,
                    run.font.spacing);
      cairo_set_source_rgba(draw, ink->color.red / 65535.0, ink->color.green / 65535.0,
                            ink->color.blue / 65535.0, 1);
      if (run.decoration & 1) {
        box(draw, left, top + face->ascent + 1, span_width, 1, scale);
      }
      if (run.decoration & 2) {
        box(draw, left, top + face->ascent / 2, span_width, 1, scale);
      }
      if (run.decoration) {
        cairo_fill(draw);
      }
      at = end;
    }
  }
  if (editor->comp_start != editor->comp_end) {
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
                (editor->multiline ? (line_height - font->height) / 2 : 0);
      fill(draw, editor->color, x + left, top + font->ascent + 1, right - left, 1,
           scale);
    }
  }
  size_t row = text_layout_row(&layout, editor->cursor, editor->upstream);
  TextLine line = layout.lines[row];
  int caret = text_layout_width(&layout, line.start, editor->cursor);
  if (editor->multiline && caret >= width && width > 0) {
    caret = width - 1;
  }
  int top = y + (int)row * line_height +
            (editor->multiline ? (line_height - font->height) / 2 : 0);
  fill(draw, editor->color, x + caret, top, 1, font->height, scale);
  text_layout_dispose(&layout);
  cairo_restore(draw);
}
