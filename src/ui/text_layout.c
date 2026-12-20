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
    size_t capacity = layout->capacity * 2;
    if (capacity < layout->capacity || capacity > SIZE_MAX / sizeof(TextLine)) {
      abort();
    }
    TextLine *old = layout->lines == &layout->first ? NULL : layout->lines;
    TextLine *lines = realloc(old, capacity * sizeof *lines);
    if (!lines) {
      abort();
    }
    if (layout->capacity == 1) {
      lines[0] = layout->first;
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
  if (end == layout->length) {
    return text_font_width(font, layout->text + start);
  }
  char local[128];
  size_t length = end - start;
  char *text = local;
  if (length >= sizeof local) {
    if (!layout->scratch) {
      layout->scratch = malloc(layout->length + 1);
      if (!layout->scratch) {
        abort();
      }
    }
    text = layout->scratch;
  }
  memcpy(text, layout->text + start, length);
  text[length] = 0;
  return text_font_width(font, text);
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
    width += run->box_width ? (run->box_width > 0 ? run->box_width : 0)
                            : range_width(layout, start, stop, run->font);
    start = stop;
  }
  return width;
}

static int same_font(TextFont a, TextFont b) {
  return a.font == b.font && a.size == b.size && a.weight == b.weight &&
         a.italic == b.italic && a.spacing == b.spacing;
}

/* Editing one paragraph changes its whole-text cache key. Remember the exact
 * bytes that decided each visual row instead, including the first overflowing
 * character (often beyond a word boundary). Never retain a view or a pointer
 * into an editor's mutable buffer. */
enum { ROW_SLOTS = 1024, ROW_PROBES = 8, ROW_BYTES = 192 };

typedef struct {
  TextFont font;
  int width;
  uint32_t used;
  unsigned char checked, end, next;
  char bytes[ROW_BYTES];
} WrappedRow;

static WrappedRow rows[ROW_SLOTS];
static uint32_t row_clock;

/* Widths are shaped within one run. A row that needs more than one font or
 * crosses a run boundary must go through the normal run-aware measurement. */
static WrappedRow *find_row(const char *text, size_t available, int width,
                            TextFont font, int *hit) {
  uint32_t hash = (uint32_t)width;
  for (size_t i = 0; i < 32 && i < available; i++) {
    hash = (hash ^ (unsigned char)text[i]) * 16777619u;
  }
  WrappedRow *oldest = &rows[hash % ROW_SLOTS];
  for (unsigned i = 0; i < ROW_PROBES; i++) {
    WrappedRow *row = &rows[(hash + i) % ROW_SLOTS];
    if (!row->checked) {
      return row;
    }
    if (row->width == width && row->checked <= available &&
        same_font(row->font, font) && !memcmp(row->bytes, text, row->checked)) {
      row->used = ++row_clock;
      *hit = 1;
      return row;
    }
    if (row->used < oldest->used) {
      oldest = row;
    }
  }
  return oldest;
}

static TextLine measure_row(TextLayout *layout, size_t start, int width,
                            TextBreakMode mode, int reuse_rows) {
  const char *text = layout->text;
  TextFont font = layout->font;
  size_t available = 0;
  WrappedRow *row = NULL;
  if (reuse_rows && start < layout->length) {
    size_t stop = layout->length;
    if (layout->run_count) {
      const TextRun *run = &layout->runs[text_layout_run(layout, start)];
      if (run->end < stop) {
        stop = run->end;
      }
      if (run->box_width) {
        stop = start;
      }
      font = run->font;
    }
    /* Only the final run may include the terminating NUL in a cache key. */
    available = stop - start + (stop == layout->length);
    if (available >= 2) {
      int hit = 0;
      row = find_row(text + start, available, width, font, &hit);
      if (hit) {
        return (TextLine){start, start + row->end, start + row->next};
      }
    }
  }
  size_t at = start, boundary = start, checked = 0;
  int has_word = 0;
  /* Preformatted rows are already broken by the producer. */
  if (mode == TEXT_HARD_BREAKS) {
    at += strcspn(text + at, "\r\n");
  }
  while (at < layout->length && text[at] != '\n' && text[at] != '\r') {
    size_t end = next_point(text, at);
    /* Spaces after a fitted word stay on its row. Rewinding to the previous
     * boundary here makes Space move a whole word before Enter splits it.
     * Keep the bytes for selection and wrap at the next printable glyph. */
    int trailing = has_word && text[at] == ' ';
    if (!trailing && at > start && text_layout_width(layout, start, end) > width) {
      checked = end - start;
      if (boundary > start) {
        at = boundary;
      }
      break;
    }
    if (text[at] == ' ' || text[at] == '\t') {
      boundary = end;
    } else {
      has_word = 1;
    }
    at = end;
  }
  size_t next = at;
  if (!checked) {
    if (at < layout->length) {
      next++;
      if (text[at] == '\r' && text[next] == '\n') {
        next++;
      }
    }
    /* Guard the end of input and changes from CR to CRLF as well. */
    checked = next - start + 1;
  }
  if (row && checked <= available && checked <= ROW_BYTES) {
    row->width = width;
    row->font = font;
    row->used = ++row_clock;
    row->checked = (unsigned char)checked;
    row->end = (unsigned char)(at - start);
    row->next = (unsigned char)(next - start);
    memcpy(row->bytes, text + start, checked);
  }
  return (TextLine){start, at, next};
}

static void layout_lines(TextLayout *layout, int width, TextBreakMode mode,
                         int reuse_rows) {
  if (mode == TEXT_SINGLE_LINE) {
    line(layout, 0, layout->length, layout->length);
    return;
  }
  size_t start = 0;
  for (;;) {
    int line_width = width - (layout->count ? 0 : layout->first_advance);
    TextLine row = measure_row(layout, start, line_width, mode, reuse_rows);
    line(layout, start, row.end, row.next);
    if (row.next == layout->length) {
      if (row.end < row.next) {
        line(layout, row.next, row.next, row.next);
      }
      break;
    }
    start = row.next;
  }
}

static void init_layout(TextLayout *layout, const char *text, TextFont font,
                        const TextRun *runs, size_t run_count) {
  *layout = (TextLayout){.text = text,
                         .length = strlen(text),
                         .capacity = 1,
                         .lines = &layout->first,
                         .font = font,
                         .runs = runs,
                         .run_count = run_count};
}

void text_layout_init(TextLayout *layout, const char *text, int width, int multiline,
                      TextFont font) {
  text_layout_init_runs(layout, text, width, multiline, font, NULL, 0);
}

void text_layout_init_runs(TextLayout *layout, const char *text, int width,
                           int multiline, TextFont font, const TextRun *runs,
                           size_t run_count) {
  init_layout(layout, text, font, runs, run_count);
  layout_lines(layout, width, multiline ? TEXT_WRAP : TEXT_SINGLE_LINE,
               multiline && layout->length >= 32);
}

enum {
  WRAP_CACHE_SLOTS = 512,
  WRAP_CACHE_PROBES = 16,
  WRAP_CACHE_BYTES = 4096,
  WRAP_CACHE_LINES = 64,
  WRAP_CACHE_RUNS = 32
};

typedef struct {
  uint64_t hash, used;
  size_t length, line_count, run_count;
  int width, first_advance;
  TextFont font;
  char *text;
  TextRun *runs;
  TextLine *lines;
} CachedWrap;

static CachedWrap wraps[WRAP_CACHE_SLOTS];
static uint64_t wrap_clock;

static void wrap_dispose(CachedWrap *wrap) {
  free(wrap->text);
  free(wrap->runs);
  free(wrap->lines);
  *wrap = (CachedWrap){0};
}

void text_layout_clear_cache(void) {
  memset(rows, 0, sizeof rows);
  row_clock = 0;
  for (size_t i = 0; i < WRAP_CACHE_SLOTS; i++) {
    wrap_dispose(&wraps[i]);
  }
}

static int wrap_matches(const CachedWrap *wrap, const TextLayout *layout, int width,
                        uint64_t hash) {
  if (wrap->hash != hash || wrap->length != layout->length || wrap->width != width ||
      wrap->first_advance != layout->first_advance ||
      wrap->run_count != layout->run_count || !same_font(wrap->font, layout->font) ||
      memcmp(wrap->text, layout->text, layout->length)) {
    return 0;
  }
  for (size_t i = 0; i < layout->run_count; i++) {
    if (wrap->runs[i].end != layout->runs[i].end ||
        wrap->runs[i].box_width != layout->runs[i].box_width ||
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
                             TextBreakMode mode, TextFont font, const TextRun *runs,
                             size_t run_count) {
  text_layout_init_flow(layout, text, width, mode, font, runs, run_count, 0);
}

void text_layout_init_flow(TextLayout *layout, const char *text, int width,
                           TextBreakMode mode, TextFont font, const TextRun *runs,
                           size_t run_count, int first_advance) {
  init_layout(layout, text, font, runs, run_count);
  layout->first_advance = first_advance;
  size_t length = layout->length;
  if (mode != TEXT_WRAP || length < 2 || length > WRAP_CACHE_BYTES ||
      run_count > WRAP_CACHE_RUNS) {
    layout_lines(layout, width, mode, 0);
    return;
  }
  /* Offsets depend on the original wrapping metrics and bytes, but not where
   * the paragraph is laid out. Keep them across viewport-only translations. */
  uint64_t hash = (uint32_t)width ^ ((uint64_t)(unsigned)font.size << 32);
  for (size_t i = 0; i < length; i++) {
    hash = (hash ^ (unsigned char)text[i]) * UINT64_C(1099511628211);
  }
  hash ^= hash >> 32;
  /* An odd step visits distinct slots in this power-of-two table. Bound the
   * search and evict the oldest candidate if the neighborhood is full. */
  size_t step = (hash >> 16) | 1;
  CachedWrap *wrap = &wraps[hash % WRAP_CACHE_SLOTS];
  for (size_t i = 0; i < WRAP_CACHE_PROBES; i++) {
    CachedWrap *slot = &wraps[(hash + i * step) % WRAP_CACHE_SLOTS];
    if (!slot->text) {
      wrap = slot;
      break;
    }
    if (wrap_matches(slot, layout, width, hash)) {
      slot->used = ++wrap_clock;
      if (slot->line_count == 1) {
        layout->first = (TextLine){0, length, length};
      } else {
        layout->lines = wrap_copy(slot->lines, slot->line_count * sizeof *slot->lines);
      }
      layout->count = layout->capacity = slot->line_count;
      return;
    }
    if (slot->used < wrap->used) {
      wrap = slot;
    }
  }
  layout_lines(layout, width, mode, 0);
  if (layout->count <= WRAP_CACHE_LINES) {
    wrap_dispose(wrap);
    *wrap = (CachedWrap){
        .hash = hash,
        .used = ++wrap_clock,
        .length = length,
        .line_count = layout->count,
        .run_count = run_count,
        .width = width,
        .first_advance = first_advance,
        .font = font,
        .text = wrap_copy(text, length),
        .runs = wrap_copy(runs, run_count * sizeof *runs),
        .lines = layout->count == 1
                     ? NULL
                     : wrap_copy(layout->lines, layout->count * sizeof *layout->lines)};
  }
}

void text_layout_dispose(TextLayout *layout) {
  free(layout->scratch);
  if (layout->lines != &layout->first) {
    free(layout->lines);
  }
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
