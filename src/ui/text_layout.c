#include "text_layout.h"
#include "../platform.h"
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static size_t next_point(const char *s, size_t at) {
  if (!s[at]) {
    return at;
  }
  do {
    at++;
  } while (((unsigned char)s[at] & 0xc0) == 0x80);
  return at;
}

static void line(TextLayout *layout, size_t start, size_t end, size_t next) {
  if (layout->count == layout->capacity) {
    size_t capacity = layout->capacity ? layout->capacity * 2 : 8;
    if (capacity < layout->capacity || capacity > SIZE_MAX / sizeof(TextLine)) {
      abort();
    }
    TextLine *lines = realloc(layout->lines, capacity * sizeof *lines);
    if (!lines) {
      abort();
    }
    layout->lines = lines;
    layout->capacity = capacity;
  }
  layout->lines[layout->count++] = (TextLine){start, end, next};
}

int text_font_width(TextFont f, const char *text) {
  size_t count = 0;
  for (size_t i = 0; text[i]; i++) {
    if (((unsigned char)text[i] & 0xc0) != 0x80) {
      count++;
    }
  }
  return platform_text_width(f.font, f.size, f.weight, f.italic, text) +
         (int)lroundf(count * f.spacing);
}

static int range_width(TextLayout *layout, size_t start, size_t end, TextFont font) {
  memcpy(layout->scratch, layout->text + start, end - start);
  layout->scratch[end - start] = 0;
  return text_font_width(font, layout->scratch);
}

size_t text_layout_run(const TextLayout *layout, size_t offset) {
  size_t left = 0, right = layout->run_count;
  while (left < right) {
    size_t mid = left + (right - left) / 2;
    if (offset < layout->runs[mid].end) {
      right = mid;
    } else {
      left = mid + 1;
    }
  }
  return left;
}

int text_layout_width(TextLayout *layout, size_t start, size_t end) {
  if (start > end || end > layout->length) {
    abort();
  }
  if (!layout->run_count) {
    return range_width(layout, start, end, layout->font);
  }
  int width = 0;
  for (size_t i = text_layout_run(layout, start); start < end; i++) {
    const TextRun *run = &layout->runs[i];
    size_t stop = run->end < end ? run->end : end;
    width += range_width(layout, start, stop, run->font);
    start = stop;
  }
  return width;
}

static void layout_lines(TextLayout *layout, int width, int multiline) {
  const char *text = layout->text;
  layout->scratch = malloc(layout->length + 1);
  if (!layout->scratch) {
    abort();
  }
  if (!multiline) {
    line(layout, 0, layout->length, layout->length);
    return;
  }
  size_t start = 0;
  for (;;) {
    size_t at = start, boundary = start;
    int wrapped = 0;
    while (at < layout->length && text[at] != '\n' && text[at] != '\r') {
      size_t end = next_point(text, at);
      if (at > start && text_layout_width(layout, start, end) > width) {
        if (boundary > start) {
          at = boundary;
        }
        wrapped = 1;
        break;
      }
      if (text[at] == ' ' || text[at] == '\t') {
        boundary = end;
      }
      at = end;
    }
    size_t next = at;
    if (!wrapped && at < layout->length) {
      next++;
      if (text[at] == '\r' && text[next] == '\n') {
        next++;
      }
    }
    line(layout, start, at, next);
    if (next == layout->length) {
      if (at < next) {
        line(layout, next, next, next);
      }
      break;
    }
    start = next;
  }
}

void text_layout_init(TextLayout *layout, const char *text, int width, int multiline,
                      TextFont font) {
  *layout = (TextLayout){.text = text, .length = strlen(text), .font = font};
  layout_lines(layout, width, multiline);
}

void text_layout_init_runs(TextLayout *layout, const char *text, int width,
                           TextFont font, const TextRun *runs, size_t run_count) {
  *layout = (TextLayout){.text = text,
                         .length = strlen(text),
                         .font = font,
                         .runs = runs,
                         .run_count = run_count};
  layout_lines(layout, width, 1);
}

void text_layout_dispose(TextLayout *layout) {
  free(layout->scratch);
  free(layout->lines);
  *layout = (TextLayout){0};
}

size_t text_layout_row(const TextLayout *layout, size_t offset, int upstream) {
  for (size_t i = 0; i + 1 < layout->count; i++) {
    TextLine line = layout->lines[i];
    if (offset < line.next || (upstream && offset == line.end)) {
      return i;
    }
  }
  return layout->count - 1;
}

size_t text_layout_hit(TextLayout *layout, size_t row, int x, int *upstream) {
  if (row >= layout->count) {
    row = layout->count - 1;
  }
  TextLine line = layout->lines[row];
  size_t at = line.start;
  int previous = 0;
  while (at < line.end) {
    size_t next = next_point(layout->text, at);
    int width = text_layout_width(layout, line.start, next);
    if (x < previous + (width - previous) / 2) {
      break;
    }
    at = next;
    previous = width;
  }
  *upstream = at == line.end && row + 1 < layout->count && line.next == line.end;
  return at;
}
