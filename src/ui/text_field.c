#include "text_field.h"
#include "bidi.h"
#include <limits.h>
#include <stdlib.h>

static int room(int size, int before, int after) {
  const int inner = size - before - after;
  return inner < 1 ? 1 : inner;
}

static int room_width(const AppEditor *e) {
  return room(e->w, e->padding_left, e->padding_right);
}

int text_field_area(const AppEditor *e, AppClip *area) {
  *area = (AppClip){e->x + e->padding_left, e->y + e->padding_top, room_width(e),
                    room(e->h, e->padding_top, e->padding_bottom)};
  if (e->clipped) {
    *area = app_clip_intersect(*area, e->clip);
  }
  return area->w > 0 && area->h > 0;
}

void text_field_layout(const AppEditor *e, const char *text, TextLayout *layout) {
  text_layout_init_runs(
      layout, text ? text : e->text, room_width(e), e->multiline,
      (TextFont){e->font, e->size, e->weight, e->italic, e->letter_spacing}, e->runs,
      e->run_count);
  if (e->multiline && e->balanced) {
    text_layout_balance(layout, room_width(e), TEXT_WRAP);
  }
  text_layout_direct(layout, e->direction, NULL, 0);
}

int text_field_left(const AppEditor *e, TextLayout *layout, size_t row) {
  const int rtl = text_layout_rtl(layout, row);
  if (row >= layout->count || (e->align == TEXT_ALIGN_START && !rtl)) {
    return 0;
  }
  return app_editor_align_offset(text_align_side(e->align, rtl), rtl, room_width(e),
                                 text_layout_row_width(layout, row));
}

typedef struct {
  const AppEditor *e;
  const TextFieldPainter *painter;
  void *context;
  TextLayout *layout;
  int x, y, line_height;
} Field;

static int top_of(const Field *f, size_t row) {
  return f->y + (int)row * f->line_height +
         (f->e->multiline ? (f->line_height - f->painter->font_height) / 2 : 0);
}

/* The parts of a line between START and END, one box for each direction. */
static int boxes(const Field *f, size_t row, size_t start, size_t end, int y, int h,
                 unsigned long color,
                 int (*draw)(void *, int, int, int, int, unsigned long)) {
  const int left = f->x + text_field_left(f->e, f->layout, row);
  size_t count;
  const TextPiece *pieces = text_layout_row_pieces(f->layout, row, &count);
  for (size_t i = 0; i < count; i++) {
    const size_t from = start > pieces[i].start ? start : pieces[i].start;
    const size_t to = end < pieces[i].end ? end : pieces[i].end;
    if (from < to) {
      int width;
      const int x = text_layout_span(f->layout, &pieces[i], from, to, &width);
      if (!draw(f->context, left + x, y, width, h, color)) {
        return 0;
      }
    }
  }
  return 1;
}

static int letters(const Field *f, const TextPiece *piece, size_t start, size_t end,
                   int left, int top, int selected) {
  const AppEditor *e = f->e;
  const size_t index = text_layout_run(f->layout, start);
  const TextRun run =
      index < e->run_count
          ? e->runs[index]
          : (TextRun){.end = end, .font = f->layout->font, .color = e->color};
  const unsigned long ink = selected ? e->selection_color : run.color;
  size_t lead;
  int width;
  const int x = text_layout_span(f->layout, piece, start, end, &width);
  const AppText text = {.text =
                            text_layout_drawn(f->layout, start, end, piece->rtl, &lead),
                        .x = left + x,
                        .y = top,
                        .size = run.font.size,
                        .font = run.font.font,
                        .weight = (unsigned char)run.font.weight,
                        .italic = (unsigned char)run.font.italic,
                        .letter_spacing = run.font.spacing,
                        .color = ink,
                        .decoration = (unsigned char)run.decoration,
                        .decoration_color = ink};
  const int ok = f->painter->text(f->context, &text, width);
  free(text.text);
  return ok;
}

static int row_letters(const Field *f, size_t row, size_t low, size_t high) {
  const int left = f->x + text_field_left(f->e, f->layout, row);
  const int top = top_of(f, row);
  size_t count;
  const TextPiece *pieces = text_layout_row_pieces(f->layout, row, &count);
  for (size_t i = 0; i < count; i++) {
    for (size_t at = pieces[i].start; at < pieces[i].end;) {
      size_t end = pieces[i].end;
      end = at < low && end > low ? low : end;
      end = at < high && end > high ? high : end;
      if (!letters(f, &pieces[i], at, end, left, top, at >= low && at < high)) {
        return 0;
      }
      at = end;
    }
  }
  return 1;
}

/* A line break in the selection shows as a little more at the end of the line. */
enum { BREAK_WIDTH = 3 };

static int row_selection(const Field *f, size_t row, size_t low, size_t high) {
  const TextLine line = f->layout->lines[row];
  const TextFieldPainter *p = f->painter;
  const int top = top_of(f, row);
  if (!boxes(f, row, low, high, top, p->font_height, f->e->selection_bg, p->fill)) {
    return 0;
  }
  if (high <= line.end || line.next <= line.end) {
    return 1;
  }
  const int rtl = text_layout_rtl(f->layout, row);
  const int x = f->x + text_field_left(f->e, f->layout, row) +
                (rtl ? -BREAK_WIDTH : text_layout_row_width(f->layout, row));
  return p->fill(f->context, x, top, BREAK_WIDTH, p->font_height, f->e->selection_bg);
}

int text_field_paint(const AppEditor *e, const TextFieldPainter *p, void *context) {
  AppClip area;
  if (!text_field_area(e, &area)) {
    return 1;
  }
  if (*e->text && style_background_alpha(e->bg) == 255 &&
      !p->fill(context, area.x, area.y, area.w, area.h, e->bg)) {
    return 0;
  }
  TextLayout layout;
  text_field_layout(e, NULL, &layout);
  const Field f = {
      .e = e,
      .painter = p,
      .context = context,
      .layout = &layout,
      .x = e->x + e->padding_left - e->scroll,
      .y = e->y + e->padding_top +
           (e->multiline
                ? -e->scroll_y
                : (room(e->h, e->padding_top, e->padding_bottom) - p->font_height) / 2),
      .line_height = e->line_height > 0 ? e->line_height : p->font_height};
  const size_t low = e->cursor < e->anchor ? e->cursor : e->anchor;
  const size_t high = e->cursor > e->anchor ? e->cursor : e->anchor;
  int ok = 1;
  for (size_t row = 0; ok && row < layout.count; row++) {
    const TextLine line = layout.lines[row];
    const int top = top_of(&f, row);
    if (top + p->font_height <= area.y || top >= area.y + area.h) {
      continue;
    }
    if (high > line.start && low < line.next && e->selection_bg != STYLE_TRANSPARENT) {
      ok = row_selection(&f, row, low, high);
    }
    ok = ok && row_letters(&f, row, low, high);
  }
  if (ok && e->comp_start != e->comp_end) {
    /* The composition of an input method is underlined in the line where it starts. */
    const size_t row = text_layout_row(&layout, e->comp_start, 0);
    ok = boxes(&f, row, e->comp_start, e->comp_end, top_of(&f, row) + p->underline, 1,
               e->color, p->line);
  }
  if (ok) {
    const size_t row = text_layout_row(&layout, e->cursor, e->upstream);
    int caret = text_field_left(e, &layout, row) +
                text_layout_caret(&layout, row, e->cursor) -
                text_layout_rtl(&layout, row);
    if (e->multiline) {
      /* Spaces at the end of a line reach beyond the field. */
      const int last = room_width(e) - 1;
      caret = caret > last ? last : caret < 0 ? 0 : caret;
    }
    ok = p->line(context, f.x + caret, top_of(&f, row), 1, p->font_height, e->color);
  }
  text_layout_dispose(&layout);
  return ok;
}
