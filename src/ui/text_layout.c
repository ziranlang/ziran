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
  return platform_text_width(f.font, f.size, f.weight, f.italic, f.spacing, text);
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
                           int multiline, TextFont font, const TextRun *runs,
                           size_t run_count) {
  *layout = (TextLayout){.text = text,
                         .length = strlen(text),
                         .font = font,
                         .runs = runs,
                         .run_count = run_count};
  layout_lines(layout, width, multiline);
}

enum {
  WRAP_CACHE_SLOTS = 512,
  WRAP_CACHE_BYTES = 4096,
  WRAP_CACHE_LINES = 64,
  WRAP_CACHE_RUNS = 32
};

typedef struct {
  uint64_t hash;
  size_t length, line_count, run_count;
  int width;
  TextFont font;
  char *text;
  TextRun *runs;
  TextLine *lines;
} CachedWrap;

static CachedWrap wraps[WRAP_CACHE_SLOTS];

static void wrap_dispose(CachedWrap *wrap) {
  free(wrap->text);
  free(wrap->runs);
  free(wrap->lines);
  *wrap = (CachedWrap){0};
}

void text_layout_clear_cache(void) {
  for (size_t i = 0; i < WRAP_CACHE_SLOTS; i++) {
    wrap_dispose(&wraps[i]);
  }
}

static int same_font(TextFont a, TextFont b) {
  return a.font == b.font && a.size == b.size && a.weight == b.weight &&
         a.italic == b.italic && a.spacing == b.spacing;
}

static int wrap_matches(const CachedWrap *wrap, const TextLayout *layout, int width,
                        uint64_t hash) {
  if (!wrap->text || wrap->hash != hash || wrap->length != layout->length ||
      wrap->width != width || wrap->run_count != layout->run_count ||
      !same_font(wrap->font, layout->font) ||
      memcmp(wrap->text, layout->text, layout->length)) {
    return 0;
  }
  for (size_t i = 0; i < layout->run_count; i++) {
    if (wrap->runs[i].end != layout->runs[i].end ||
        !same_font(wrap->runs[i].font, layout->runs[i].font)) {
      return 0;
    }
  }
  return 1;
}

static void *wrap_copy(const void *source, size_t bytes) {
  if (!bytes) {
    return NULL;
  }
  void *copy = malloc(bytes);
  if (!copy) {
    abort();
  }
  return memcpy(copy, source, bytes);
}

void text_layout_init_cached(TextLayout *layout, const char *text, int width,
                             int multiline, TextFont font, const TextRun *runs,
                             size_t run_count) {
  size_t length = strlen(text);
  *layout = (TextLayout){.text = text,
                         .length = length,
                         .font = font,
                         .runs = runs,
                         .run_count = run_count};
  if (!multiline || length < 2 || length > WRAP_CACHE_BYTES ||
      run_count > WRAP_CACHE_RUNS) {
    layout_lines(layout, width, multiline);
    return;
  }
  /* Offsets depend on the original wrapping metrics and bytes, but not where
   * the paragraph is laid out. Keep them across viewport-only translations. */
  uint64_t hash = (uint32_t)width ^ ((uint64_t)(unsigned)font.size << 32);
  for (size_t i = 0; i < length; i++) {
    hash = (hash ^ (unsigned char)text[i]) * UINT64_C(1099511628211);
  }
  hash ^= hash >> 32;
  CachedWrap *wrap = &wraps[hash % WRAP_CACHE_SLOTS];
  if (wrap_matches(wrap, layout, width, hash)) {
    layout->scratch = malloc(length + 1);
    if (!layout->scratch) {
      abort();
    }
    layout->lines = wrap_copy(wrap->lines, wrap->line_count * sizeof *wrap->lines);
    layout->count = layout->capacity = wrap->line_count;
    return;
  }
  layout_lines(layout, width, multiline);
  if (layout->count <= WRAP_CACHE_LINES) {
    wrap_dispose(wrap);
    *wrap = (CachedWrap){
        .hash = hash,
        .length = length,
        .line_count = layout->count,
        .run_count = run_count,
        .width = width,
        .font = font,
        .text = wrap_copy(text, length),
        .runs = wrap_copy(runs, run_count * sizeof *runs),
        .lines = wrap_copy(layout->lines, layout->count * sizeof *layout->lines)};
  }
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
