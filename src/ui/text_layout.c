#include "text_layout.h"
#include "bidi.h"
#include "text_input.h"
#include "../platform.h"
#include <ctype.h>
#include <math.h>
#include <stdint.h>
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

/* U+200D, U+200F, U+202C, U+202D and U+202E. */
#define JOINER "\xe2\x80\x8d"
#define RTL_MARK "\xe2\x80\x8f"
#define POP_DIRECTION "\xe2\x80\xac"
#define FORCE_LTR "\xe2\x80\xad"
#define FORCE_RTL "\xe2\x80\xae"

enum { MARK = 3 };

/* Whether a cut at AT goes through letters that connect. */
static int cuts(const char *text, size_t at) {
  if (!at || (unsigned char)text[at] < 0xd8) {
    return 0;
  }
  size_t before = at;
  uint32_t left, right = text_point(text, at);
  do {
    do {
      before--;
    } while (before && ((unsigned char)text[before] & 0xc0) == 0x80);
    left = text_point(text, before);
  } while (before && bidi_transparent(left));
  while (bidi_transparent(right)) {
    at = next_point(text, at);
    right = text_point(text, at);
  }
  return bidi_connects(left, right);
}

int text_part_width(TextFont font, const char *text, size_t length) {
  char room[256];
  char *part = length + MARK < sizeof room ? room : malloc(length + MARK + 1);
  if (!part) {
    abort();
  }
  memcpy(part, text, length);
  strcpy(part + length, cuts(text, length) ? JOINER : "");
  const int width = text_font_width(font, part);
  if (part != room) {
    free(part);
  }
  return width;
}

static int range_width(TextLayout *layout, size_t start, size_t end, TextFont font) {
  if (layout->forced && start < end) {
    size_t lead;
    char *drawn =
        text_layout_drawn(layout, start, end, layout->levels[start] & 1, &lead);
    const int width = text_font_width(font, drawn);
    free(drawn);
    return width;
  }
  const int before = layout->levels && cuts(layout->text, start);
  const int after = layout->levels && cuts(layout->text, end);
  if (end == layout->length && !before) {
    return text_font_width(font, layout->text + start);
  }
  char local[128];
  size_t length = end - start;
  char *text = local;
  if (length + 2 * MARK >= sizeof local) {
    if (!layout->scratch) {
      layout->scratch = malloc(layout->length + 2 * MARK + 1);
      if (!layout->scratch) {
        abort();
      }
    }
    text = layout->scratch;
  }
  strcpy(text, before ? JOINER : "");
  char *at = text + (before ? MARK : 0);
  memcpy(at, layout->text + start, length);
  strcpy(at + length, after ? JOINER : "");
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

/* How a character takes part in line breaking. */
typedef enum {
  LINE_LETTER,
  LINE_IDEOGRAPH, /* A line may break on both sides. */
  LINE_PICTURE,   /* Like an ideograph, whatever word-break says. */
  LINE_SYLLABLE,  /* Scripts without spaces between words. */
  LINE_OPEN,      /* Stays with the next character. */
  LINE_WIDE_OPEN, /* The same, and a line may break before it. */
  LINE_CLOSE,     /* Stays with the previous character. */
  LINE_AFTER,     /* The same, and a line may break after it. */
  LINE_DASH,      /* A line may break on both sides, not between two. */
  LINE_GLUE,      /* Stays with both. */
  LINE_QUOTE,     /* Opens. Like glue, except between ideographs. */
  LINE_UNQUOTE    /* The same, and closes. */
} LineClass;

static const struct {
  uint32_t first, last;
  unsigned char kind;
} line_classes[] = {{0xa0, 0xa0, LINE_GLUE},           {0xa1, 0xa1, LINE_OPEN},
                    {0xa2, 0xa2, LINE_CLOSE},          {0xa3, 0xa5, LINE_OPEN},
                    {0xab, 0xab, LINE_QUOTE},          {0xb0, 0xb0, LINE_CLOSE},
                    {0xb1, 0xb1, LINE_OPEN},           {0xbb, 0xbb, LINE_UNQUOTE},
                    {0xbf, 0xbf, LINE_OPEN},           {0x58a, 0x58a, LINE_AFTER},
                    {0x5be, 0x5be, LINE_AFTER},        {0xe01, 0xe3a, LINE_SYLLABLE},
                    {0xe40, 0xe4e, LINE_SYLLABLE},     {0xe81, 0xec6, LINE_SYLLABLE},
                    {0xedc, 0xedf, LINE_SYLLABLE},     {0x1000, 0x103f, LINE_SYLLABLE},
                    {0x1050, 0x108f, LINE_SYLLABLE},   {0x1780, 0x17d3, LINE_SYLLABLE},
                    {0x2000, 0x2006, LINE_AFTER},      {0x2007, 0x2007, LINE_GLUE},
                    {0x2008, 0x200b, LINE_AFTER},      {0x200e, 0x200f, LINE_CLOSE},
                    {0x2010, 0x2010, LINE_AFTER},      {0x2011, 0x2011, LINE_GLUE},
                    {0x2012, 0x2013, LINE_AFTER},      {0x2014, 0x2014, LINE_DASH},
                    {0x2018, 0x2018, LINE_QUOTE},      {0x2019, 0x2019, LINE_UNQUOTE},
                    {0x201a, 0x201c, LINE_QUOTE},      {0x201d, 0x201d, LINE_UNQUOTE},
                    {0x201e, 0x201f, LINE_QUOTE},      {0x2024, 0x2027, LINE_AFTER},
                    {0x202f, 0x202f, LINE_GLUE},       {0x2030, 0x2037, LINE_CLOSE},
                    {0x2039, 0x2039, LINE_QUOTE},      {0x203a, 0x203a, LINE_UNQUOTE},
                    {0x203c, 0x203d, LINE_AFTER},      {0x2044, 0x2044, LINE_CLOSE},
                    {0x2047, 0x2049, LINE_AFTER},      {0x2060, 0x2060, LINE_GLUE},
                    {0x20a0, 0x20cf, LINE_OPEN},       {0x2103, 0x2103, LINE_CLOSE},
                    {0x2109, 0x2109, LINE_CLOSE},      {0x231a, 0x231b, LINE_PICTURE},
                    {0x23f0, 0x23f3, LINE_PICTURE},    {0x2600, 0x2603, LINE_PICTURE},
                    {0x2614, 0x2615, LINE_PICTURE},    {0x261a, 0x261f, LINE_PICTURE},
                    {0x2639, 0x263b, LINE_PICTURE},    {0x26bd, 0x26c8, LINE_PICTURE},
                    {0x26f7, 0x26fa, LINE_PICTURE},    {0x26fd, 0x2704, LINE_PICTURE},
                    {0x2708, 0x270d, LINE_PICTURE},    {0x2764, 0x2764, LINE_PICTURE},
                    {0x2e80, 0x2fff, LINE_IDEOGRAPH},  {0x3000, 0x3002, LINE_AFTER},
                    {0x3003, 0x3004, LINE_IDEOGRAPH},  {0x3005, 0x3005, LINE_AFTER},
                    {0x3006, 0x3007, LINE_IDEOGRAPH},  {0x3012, 0x3013, LINE_IDEOGRAPH},
                    {0x301c, 0x301c, LINE_AFTER},      {0x301d, 0x301d, LINE_WIDE_OPEN},
                    {0x301e, 0x301f, LINE_AFTER},      {0x3020, 0x303a, LINE_IDEOGRAPH},
                    {0x303b, 0x303c, LINE_AFTER},      {0x303d, 0x309a, LINE_IDEOGRAPH},
                    {0x309b, 0x309e, LINE_AFTER},      {0x309f, 0x309f, LINE_IDEOGRAPH},
                    {0x30a0, 0x30a0, LINE_AFTER},      {0x30a1, 0x30fa, LINE_IDEOGRAPH},
                    {0x30fb, 0x30fb, LINE_AFTER},      {0x30fc, 0x30fc, LINE_IDEOGRAPH},
                    {0x30fd, 0x30fe, LINE_AFTER},      {0x30ff, 0xa4cf, LINE_IDEOGRAPH},
                    {0xac00, 0xd7a3, LINE_IDEOGRAPH},  {0xf900, 0xfaff, LINE_IDEOGRAPH},
                    {0xfe30, 0xfe34, LINE_IDEOGRAPH},  {0xfeff, 0xfeff, LINE_GLUE},
                    {0xff01, 0xff01, LINE_AFTER},      {0xff02, 0xff03, LINE_IDEOGRAPH},
                    {0xff04, 0xff04, LINE_OPEN},       {0xff05, 0xff05, LINE_CLOSE},
                    {0xff06, 0xff07, LINE_IDEOGRAPH},  {0xff08, 0xff08, LINE_WIDE_OPEN},
                    {0xff09, 0xff09, LINE_AFTER},      {0xff0a, 0xff0b, LINE_IDEOGRAPH},
                    {0xff0c, 0xff0c, LINE_AFTER},      {0xff0d, 0xff0d, LINE_IDEOGRAPH},
                    {0xff0e, 0xff0e, LINE_AFTER},      {0xff0f, 0xff19, LINE_IDEOGRAPH},
                    {0xff1a, 0xff1b, LINE_AFTER},      {0xff1c, 0xff1e, LINE_IDEOGRAPH},
                    {0xff1f, 0xff1f, LINE_AFTER},      {0xff20, 0xff3a, LINE_IDEOGRAPH},
                    {0xff3b, 0xff3b, LINE_WIDE_OPEN},  {0xff3c, 0xff3c, LINE_IDEOGRAPH},
                    {0xff3d, 0xff3d, LINE_AFTER},      {0xff3e, 0xff5a, LINE_IDEOGRAPH},
                    {0xff5b, 0xff5b, LINE_WIDE_OPEN},  {0xff5c, 0xff5c, LINE_IDEOGRAPH},
                    {0xff5d, 0xff5d, LINE_AFTER},      {0xff5e, 0xff5e, LINE_IDEOGRAPH},
                    {0xff5f, 0xff5f, LINE_WIDE_OPEN},  {0xff60, 0xff61, LINE_AFTER},
                    {0xff62, 0xff62, LINE_WIDE_OPEN},  {0xff63, 0xff65, LINE_AFTER},
                    {0xff66, 0xff9d, LINE_IDEOGRAPH},  {0xff9e, 0xff9f, LINE_AFTER},
                    {0xffa0, 0xffdc, LINE_IDEOGRAPH},  {0xffe0, 0xffe0, LINE_CLOSE},
                    {0xffe1, 0xffe1, LINE_OPEN},       {0xffe2, 0xffe4, LINE_IDEOGRAPH},
                    {0xffe5, 0xffe6, LINE_OPEN},       {0xfffc, 0xfffc, LINE_PICTURE},
                    {0x1f000, 0x1f0ff, LINE_PICTURE},  {0x1f1e6, 0x1f64f, LINE_PICTURE},
                    {0x1f680, 0x1f6ff, LINE_PICTURE},  {0x1f900, 0x1faff, LINE_PICTURE},
                    {0x20000, 0x3fffd, LINE_IDEOGRAPH}};

static LineClass line_class(uint32_t point) {
  if (point < 0x80) {
    return !point                              ? LINE_GLUE
           : strchr("([{$", (int)point)        ? LINE_OPEN
           : strchr("!),.:;?]}/%", (int)point) ? LINE_CLOSE
           : strchr("\"'", (int)point)         ? LINE_GLUE
           : point == '-'                      ? LINE_AFTER
                                               : LINE_LETTER;
  }
  if (point >= 0x3008 && point <= 0x301b && (point < 0x3012 || point > 0x3013)) {
    return point & 1 ? LINE_AFTER : LINE_WIDE_OPEN; /* Pairs of brackets. */
  }
  size_t low = 0, high = sizeof line_classes / sizeof *line_classes;
  while (low < high) {
    size_t mid = low + (high - low) / 2;
    if (line_classes[mid].last < point) {
      low = mid + 1;
    } else {
      high = mid;
    }
  }
  return low < sizeof line_classes / sizeof *line_classes &&
                 line_classes[low].first <= point
             ? (LineClass)line_classes[low].kind
             : LINE_LETTER;
}

static int ascii_break(uint32_t earlier, uint32_t before, uint32_t after) {
  if (before == '-') {
    if (after >= '0' && after <= '9') {
      return earlier < 0x80 && isalnum((int)earlier);
    }
    return !strchr("!$),./:;?]}", (int)after);
  }
  if (before == '?') {
    return !strchr("!\"'),./:;?]}", (int)after);
  }
  return strchr("(<[{", (int)after) && !isalnum((int)before) &&
         !strchr("$'(/<@[^_`{", (int)before);
}

static int wide(LineClass kind) {
  return kind == LINE_IDEOGRAPH || kind == LINE_WIDE_OPEN || kind == LINE_AFTER;
}

/* Whether a line may end between the characters at BEFORE and AT, as in Chromium.
 * EARLIER is the character in front of them. The caller handles spaces. */
static int line_break_between(uint32_t earlier, uint32_t before, const char *text,
                              size_t at, TextBreakMode mode) {
  uint32_t after = text_point(text, at);
  if (before < 0x80 && after < 0x80) {
    int breaks = ascii_break(earlier, before, after);
    if (breaks || !(mode & TEXT_BREAK_ALL)) {
      return breaks;
    }
  }
  LineClass a = line_class(before), b = line_class(after);
  if (mode & TEXT_BREAK_ALL) {
    a = a == LINE_LETTER || before == '-' ? LINE_IDEOGRAPH : a;
    b = b == LINE_LETTER || after == '-' ? LINE_IDEOGRAPH : b;
  }
  if (b == LINE_QUOTE) {
    return a == LINE_IDEOGRAPH &&
           wide(line_class(text_point(text, next_point(text, at))));
  }
  if (a == LINE_UNQUOTE) {
    return b == LINE_IDEOGRAPH && wide(line_class(earlier));
  }
  if (a == LINE_GLUE || b == LINE_GLUE || a == LINE_QUOTE || b == LINE_UNQUOTE ||
      a == LINE_OPEN || a == LINE_WIDE_OPEN || b == LINE_CLOSE || b == LINE_AFTER) {
    return 0;
  }
  if (a == LINE_AFTER || b == LINE_WIDE_OPEN) {
    return 1;
  }
  if (a == LINE_DASH || b == LINE_DASH) {
    return a != b;
  }
  if (a == LINE_SYLLABLE && b == LINE_SYLLABLE) {
    return 1;
  }
  if ((mode & TEXT_KEEP_ALL) && a <= LINE_IDEOGRAPH && b <= LINE_IDEOGRAPH) {
    return 0;
  }
  return a == LINE_IDEOGRAPH || a == LINE_PICTURE || b == LINE_IDEOGRAPH ||
         b == LINE_PICTURE;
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
  size_t at = start, boundary = start, character = start, checked = 0;
  uint32_t earlier = 0, before = 0;
  int has_word = 0, too_long = 0, wrapped = 0;
  /* Preformatted rows are already broken by the producer. */
  if (mode == TEXT_HARD_BREAKS) {
    at += strcspn(text + at, "\r\n");
  }
  while (at < layout->length && text[at] != '\n' && text[at] != '\r') {
    size_t end = next_point(text, at);
    int space = text[at] == ' ' || text[at] == '\t';
    if (at == start || !text_joins(text, at)) {
      if (at > start && !space && before != ' ' && before != '\t' &&
          line_break_between(earlier, before, text, at, mode)) {
        boundary = at;
      }
      earlier = before;
      before = text_point(text, at);
      character = at;
    }
    /* Spaces after a fitted word stay on its row. Rewinding to the previous
     * boundary here makes Space move a whole word before Enter splits it.
     * Keep the bytes for selection and wrap at the next printable glyph. */
    int trailing = has_word && text[at] == ' ';
    if (!trailing && at > start &&
        (too_long || text_layout_width(layout, start, end) > width)) {
      /* Whether a line ends before a quote depends on the character after it. */
      checked = (text[end] ? next_point(text, end) : end + 1) - start;
      too_long = 1;
      size_t stop = boundary > start         ? boundary
                    : mode & TEXT_KEEP_WORDS ? start
                                             : character;
      if (stop > start) {
        at = stop;
        wrapped = 1;
        break;
      }
    }
    if (space) {
      boundary = end;
    } else {
      has_word = 1;
    }
    at = end;
  }
  size_t next = at;
  if (!wrapped) {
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

enum { BALANCED_BYTES = 4096 };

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

/* The narrowest width that needs no more lines gives lines of similar lengths. */
void text_layout_balance(TextLayout *layout, int width, TextBreakMode mode) {
  if (layout->count < 2 || layout->length > BALANCED_BYTES) {
    return;
  }
  int least = 0, most = width;
  while (most - least > 1) {
    const int middle = least + (most - least) / 2;
    TextLayout trial;
    init_layout(&trial, layout->text, layout->font, layout->runs, layout->run_count);
    trial.first_advance = layout->first_advance;
    layout_lines(&trial, middle, mode, 0);
    int fits = trial.count <= layout->count;
    /* A word that sticks out of the narrower lines may still leave its box. */
    for (size_t i = 0; fits && i < trial.count; i++) {
      size_t end = trial.lines[i].end;
      while (end > trial.lines[i].start && layout->text[end - 1] == ' ') {
        end--;
      }
      fits = text_layout_width(&trial, trial.lines[i].start, end) <= middle;
    }
    if (fits) {
      memcpy(layout->lines, trial.lines, trial.count * sizeof *trial.lines);
      layout->count = trial.count;
      most = middle;
    } else {
      least = middle;
    }
    text_layout_dispose(&trial);
  }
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
  TextBreakMode mode;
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
                        TextBreakMode mode, uint64_t hash) {
  if (wrap->hash != hash || wrap->length != layout->length || wrap->width != width ||
      wrap->mode != mode || wrap->first_advance != layout->first_advance ||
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

static void flow_lines(TextLayout *layout, const char *text, int width,
                       TextBreakMode mode, TextFont font, const TextRun *runs,
                       size_t run_count, int first_advance) {
  init_layout(layout, text, font, runs, run_count);
  layout->first_advance = first_advance;
  size_t length = layout->length;
  if (mode < TEXT_WRAP || length < 2 || length > WRAP_CACHE_BYTES ||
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
    if (wrap_matches(slot, layout, width, mode, hash)) {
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
  if (mode & TEXT_BALANCE) {
    text_layout_balance(layout, width, mode);
  }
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
        .mode = mode,
        .font = font,
        .text = wrap_copy(text, length),
        .runs = wrap_copy(runs, run_count * sizeof *runs),
        .lines = layout->count == 1
                     ? NULL
                     : wrap_copy(layout->lines, layout->count * sizeof *layout->lines)};
  }
}

void text_layout_init_flow(TextLayout *layout, const char *text, int width,
                           TextBreakMode mode, TextFont font, const TextRun *runs,
                           size_t run_count, int first_advance) {
  flow_lines(layout, text, width, mode, font, runs, run_count, first_advance);
  /* A break at the end of the text starts no line of its own. */
  layout->count -=
      layout->count > 1 && layout->lines[layout->count - 1].start == layout->length;
}

void text_layout_init_cached(TextLayout *layout, const char *text, int width,
                             TextBreakMode mode, TextFont font, const TextRun *runs,
                             size_t run_count) {
  text_layout_init_flow(layout, text, width, mode, font, runs, run_count, 0);
}

int text_layout_minimum(const char *text, TextBreakMode mode, TextFont font,
                        const TextRun *runs, size_t run_count) {
  TextLayout layout;
  int widest = 0;
  text_layout_init_cached(&layout, text, 0, mode, font, runs, run_count);
  for (size_t i = 0; i < layout.count; i++) {
    TextLine line = layout.lines[i];
    while (mode >= TEXT_WRAP && line.end > line.start && text[line.end - 1] == ' ') {
      line.end--;
    }
    int width = text_layout_width(&layout, line.start, line.end);
    if (width > widest) {
      widest = width;
    }
  }
  text_layout_dispose(&layout);
  return widest;
}

void text_layout_dispose(TextLayout *layout) {
  free(layout->scratch);
  free(layout->levels);
  if (layout->pieces != &layout->one) {
    free(layout->pieces);
  }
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
  size_t at = line.start, count;
  const TextPiece *pieces = text_layout_row_pieces(layout, row, &count);
  /* The piece under the point, or the one at the end that it is past. */
  size_t under = 0;
  while (under + 1 < count && x >= pieces[under + 1].x) {
    under++;
  }
  if (count) {
    const TextPiece *piece = &pieces[under];
    const int rtl = piece->rtl;
    int width = 0, previous = 0;
    at = piece->start;
    while (at < piece->end) {
      size_t next = next_point(layout->text, at);
      const int left = text_layout_span(layout, piece, piece->start, next, &width);
      const int middle = (width - previous) / 2;
      if (rtl ? x >= left + middle : x < left + previous + middle) {
        break;
      }
      at = next;
      previous = width;
    }
    const int base = text_layout_rtl(layout, row);
    if (rtl != base && (at == piece->start || at == piece->end)) {
      /* Beside another direction the point belongs to the text that runs like the
       * paragraph, and at the edge of a line to its start or end. */
      const int right = (at == piece->start) == rtl;
      const size_t beside = right ? under + 1 : under - 1;
      if (beside >= count) {
        at = right != base ? line.end : line.start;
      } else if (pieces[beside].rtl == base) {
        at = right != base ? pieces[beside].start : pieces[beside].end;
      }
    }
  }
  *upstream = at == line.end && row + 1 < layout->count && line.next == line.end;
  return at;
}

int text_layout_plain(const char *text, size_t length) {
  for (size_t at = 0; at < length; at++) {
    const unsigned char byte = (unsigned char)text[at];
    /* Hebrew and Arabic begin at U+0590. Most of what is above has no order either. */
    if (byte < 0xd6 || byte == 0xe1 || (byte >= 0xe3 && byte <= 0xee)) {
      continue;
    }
    const BidiType type = bidi_type(text_point(text, at));
    if (type == BIDI_R || type == BIDI_AL || type == BIDI_AN || type >= BIDI_LRE) {
      return 0;
    }
  }
  return 1;
}

int text_first_direction(const char *text, size_t length) {
  for (size_t at = 0; at < length; at = next_point(text, at)) {
    const BidiType type = bidi_type(text_point(text, at));
    if (type <= BIDI_AL) {
      return type == BIDI_L ? BIDI_LTR : BIDI_RTL;
    }
  }
  return BIDI_AUTO;
}

enum { LEVEL = 127, FROM_RIGHT = 128 };

typedef struct {
  BidiCharacter *items;
  size_t *places; /* Of the bytes, or SIZE_MAX for what a frame adds. */
  size_t count, room;
} Paragraph;

static void put(Paragraph *text, uint32_t point, unsigned type, size_t place) {
  if (text->count == text->room) {
    text->room = text->room ? text->room * 2 : 64;
    text->items = realloc(text->items, text->room * sizeof *text->items);
    text->places = realloc(text->places, text->room * sizeof *text->places);
    if (!text->items || !text->places) {
      abort();
    }
  }
  text->items[text->count] =
      (BidiCharacter){.point = point, .type = (unsigned char)type};
  text->places[text->count++] = place;
}

/* Opens the frames from OUTER, which is around INNER, to INNER. */
static void open_frames(Paragraph *text, const TextFrame *frames, int outer,
                        int inner) {
  if (inner != outer) {
    open_frames(text, frames, outer, frames[inner - 1].around);
    put(text, 0, frames[inner - 1].opens, SIZE_MAX);
  }
}

static int encloses(const TextFrame *frames, int outer, int inner) {
  while (inner && inner != outer) {
    inner = frames[inner - 1].around;
  }
  return inner == outer;
}

static void enter_frame(Paragraph *text, const TextFrame *frames, int from, int to) {
  while (!encloses(frames, from, to)) {
    const unsigned opened = frames[from - 1].opens;
    put(text, 0, opened >= BIDI_LRI ? BIDI_PDI : BIDI_PDF, SIZE_MAX);
    from = frames[from - 1].around;
  }
  open_frames(text, frames, from, to);
}

void text_layout_direct(TextLayout *layout, int direction, const TextFrame *frames,
                        int whole) {
  if (direction != BIDI_RTL && !frames &&
      text_layout_plain(layout->text, layout->length)) {
    return;
  }
  layout->levels = malloc(layout->length + 1);
  if (!layout->levels) {
    abort();
  }
  Paragraph text = {0};
  size_t at = 0;
  for (;;) {
    int frame = 0;
    text.count = 0;
    size_t start = at;
    while (at < layout->length && layout->text[at] != '\n') {
      if (frames) {
        const size_t run = text_layout_run(layout, at);
        const int next = run < layout->run_count && layout->runs[run].frame
                             ? layout->runs[run].frame
                             : whole;
        enter_frame(&text, frames, frame, next);
        frame = next;
        layout->forced |= next && (frames[next - 1].opens == BIDI_LRO ||
                                   frames[next - 1].opens == BIDI_RLO);
      }
      const uint32_t point = text_point(layout->text, at);
      const BidiType type = bidi_type(point);
      layout->forced |= type == BIDI_LRO || type == BIDI_RLO;
      put(&text, point, type, at);
      at = next_point(layout->text, at);
    }
    const int base = bidi_resolve(text.items, text.count, direction);
    const unsigned char side = base ? FROM_RIGHT : 0;
    for (size_t i = text.count, ends = 0; i--;) { /* Rule L1 for tabs */
      const unsigned type = text.items[i].type;
      ends = type == BIDI_S || type == BIDI_B ||
             (ends && (type == BIDI_WS || type == BIDI_BN || type >= BIDI_LRE));
      if (ends && text.items[i].level != BIDI_REMOVED) {
        text.items[i].level = (unsigned char)base;
      }
    }
    unsigned char level = (unsigned char)base;
    size_t byte = start;
    for (size_t i = 0; i < text.count; i++) {
      if (text.places[i] == SIZE_MAX) {
        continue;
      }
      /* Characters without a level go with the one before them. */
      level = text.items[i].level == BIDI_REMOVED ? level : text.items[i].level;
      const size_t next = next_point(layout->text, text.places[i]);
      while (byte < next) {
        layout->levels[byte++] = level | side;
      }
    }
    layout->levels[at] = (unsigned char)base | side;
    if (at == layout->length) {
      break;
    }
    at++;
  }
  free(text.items);
  free(text.places);
}

int text_layout_rtl(const TextLayout *layout, size_t row) {
  return layout->levels && layout->count &&
         (layout->levels[layout->lines[row].start] & FROM_RIGHT) != 0;
}

int text_layout_turns(const TextLayout *layout, size_t offset) {
  return layout->levels && (layout->levels[offset] & 1);
}

static TextPiece *add_piece(TextLayout *layout, TextPiece piece) {
  if (!layout->pieces) {
    layout->pieces = &layout->one;
    layout->piece_capacity = 1;
  } else if (layout->piece_count == layout->piece_capacity) {
    TextPiece *old = layout->pieces == &layout->one ? NULL : layout->pieces;
    layout->piece_capacity = old ? layout->piece_capacity * 2 : 4;
    layout->pieces = realloc(old, layout->piece_capacity * sizeof *layout->pieces);
    if (!layout->pieces) {
      abort();
    }
    if (!old) {
      layout->pieces[0] = layout->one;
    }
  }
  layout->pieces[layout->piece_count] = piece;
  return &layout->pieces[layout->piece_count++];
}

int text_layout_piece_width(TextLayout *layout, const TextPiece *piece) {
  return piece->width >= 0 ? piece->width
                           : text_layout_width(layout, piece->start, piece->end);
}

int text_layout_span(TextLayout *layout, const TextPiece *piece, size_t start,
                     size_t end, int *width) {
  const int before = text_layout_width(layout, piece->start, start);
  const int after = end == piece->end ? text_layout_piece_width(layout, piece)
                                      : text_layout_width(layout, piece->start, end);
  *width = after - before;
  return piece->x +
         (piece->rtl ? text_layout_piece_width(layout, piece) - after : before);
}

/* Where the spaces and isolates at the end of a line begin, which stand as in the
 * paragraph: rule L1. */
static size_t line_words(const TextLayout *layout, size_t start, size_t end) {
  while (end > start) {
    size_t last = end;
    do {
      last--;
    } while (last > start && ((unsigned char)layout->text[last] & 0xc0) == 0x80);
    const BidiType type = bidi_type(text_point(layout->text, last));
    if (type < BIDI_BN || type == BIDI_ON) {
      break;
    }
    end = last;
  }
  return end;
}

const TextPiece *text_layout_pieces(TextLayout *layout, size_t start, size_t shown,
                                    size_t end, size_t *count) {
  layout->piece_count = 0;
  const unsigned char *levels = layout->levels;
  const int rtl = levels && (levels[start] & FROM_RIGHT);
  const size_t words = levels ? line_words(layout, start, end) : end;
  int highest = 0;
  for (size_t at = start; at < end;) {
    size_t stop = end;
    unsigned char level = 0;
    if (levels) {
      level = at < words ? levels[at] & LEVEL : rtl;
      stop = at < words && stop > words ? words : stop;
      for (size_t i = at + 1; i < stop && at < words; i++) {
        if ((levels[i] & LEVEL) != level) {
          stop = i;
        }
      }
    }
    if (layout->run_count) {
      const size_t run = text_layout_run(layout, at);
      const size_t last = run < layout->run_count ? layout->runs[run].end : end;
      stop = last < stop ? last : stop;
    }
    highest = level > highest ? level : highest;
    add_piece(layout, (TextPiece){at, stop, 0, -1, level & 1, level});
    at = stop;
  }
  TextPiece *pieces = layout->pieces;
  for (int level = highest; level > 0; level--) { /* Rule L2 */
    for (size_t i = 0; i < layout->piece_count; i++) {
      size_t last = i;
      while (last < layout->piece_count && pieces[last].level >= level) {
        last++;
      }
      for (size_t a = i, b = last; a + 1 < b; a++) {
        const TextPiece piece = pieces[a];
        pieces[a] = pieces[--b];
        pieces[b] = piece;
      }
      i = last;
    }
  }
  size_t used = 0;
  for (size_t i = 0; i < layout->piece_count; i++) {
    TextPiece *last = used ? &pieces[used - 1] : NULL, piece = pieces[i];
    /* Numbers have a level of their own, but follow the letters before them. */
    if (last && last->rtl == piece.rtl && last->level != piece.level &&
        (piece.rtl ? piece.end == last->start : last->end == piece.start) &&
        text_layout_run(layout, last->start) == text_layout_run(layout, piece.start)) {
      last->start = piece.rtl ? piece.start : last->start;
      last->end = piece.rtl ? last->end : piece.end;
      continue;
    }
    pieces[used++] = piece;
  }
  layout->piece_count = used;
  int x = rtl && shown < end ? text_layout_width(layout, start, shown) -
                                   text_layout_width(layout, start, end)
                             : 0;
  for (size_t i = 0; i < used; i++) {
    pieces[i].x = x;
    if (levels) {
      /* Together they are as wide as the line, whose width is in whole pixels. */
      pieces[i].width = text_layout_width(layout, start, pieces[i].end) -
                        text_layout_width(layout, start, pieces[i].start);
      x += pieces[i].width;
    } else if (i + 1 < used) {
      pieces[i].width = text_layout_width(layout, pieces[i].start, pieces[i].end);
      x += pieces[i].width;
    }
  }
  *count = used;
  return pieces;
}

/* Where the spaces at which a line wrapped begin. */
static size_t row_words(const TextLayout *layout, size_t row) {
  const TextLine line = layout->lines[row];
  size_t words = line.end;
  while (row + 1 < layout->count && line.next == line.end && words > line.start &&
         layout->text[words - 1] == ' ') {
    words--;
  }
  return words;
}

const TextPiece *text_layout_row_pieces(TextLayout *layout, size_t row, size_t *count) {
  const TextLine line = layout->lines[row];
  return text_layout_pieces(layout, line.start, row_words(layout, row), line.end,
                            count);
}

int text_layout_row_width(TextLayout *layout, size_t row) {
  return text_layout_width(layout, layout->lines[row].start, row_words(layout, row));
}

int text_layout_caret(TextLayout *layout, size_t row, size_t offset) {
  const TextLine line = layout->lines[row];
  if (!layout->levels) {
    return text_layout_width(layout, line.start, offset);
  }
  size_t count;
  const TextPiece *pieces = text_layout_row_pieces(layout, row, &count);
  const int base = text_layout_rtl(layout, row);
  const TextPiece *last = count ? &pieces[count - 1] : NULL;
  if (offset == line.start || offset == line.end) {
    return !last                            ? 0
           : (offset == line.start) != base ? pieces->x
                                            : last->x + last->width;
  }
  /* Between two directions the caret stays with the text that runs like the paragraph.
   */
  const TextPiece *best = NULL;
  for (size_t i = 0; i < count; i++) {
    const TextPiece *piece = &pieces[i];
    if (offset >= piece->start && offset <= piece->end &&
        (!best || (best->rtl != base && piece->rtl == base))) {
      best = piece;
    }
  }
  int width;
  const int x = text_layout_span(layout, best, best->start, offset, &width);
  return best->rtl ? x : x + width;
}

char *text_layout_drawn(const TextLayout *layout, size_t start, size_t end, int rtl,
                        size_t *lead) {
  const char *text = layout->text;
  const char *open = "", *close = "";
  if (rtl) {
    open = close = RTL_MARK;
  }
  /* What an override or a bdo element turns needs the same here. */
  for (size_t at = start; layout->levels && at < end; at = next_point(text, at)) {
    const BidiType type = bidi_type(text_point(text, at));
    if (rtl ? type == BIDI_L || type == BIDI_EN || type == BIDI_AN
            : type == BIDI_R || type == BIDI_AL) {
      open = rtl ? FORCE_RTL : FORCE_LTR;
      close = POP_DIRECTION;
      break;
    }
  }
  const int before = layout->levels && cuts(text, start);
  const int after = layout->levels && cuts(text, end);
  char *drawn = malloc(end - start + 4 * MARK + 1);
  if (!drawn) {
    abort();
  }
  strcpy(drawn, open);
  strcat(drawn, before ? JOINER : "");
  *lead = strlen(drawn);
  memcpy(drawn + *lead, text + start, end - start);
  strcpy(drawn + *lead + (end - start), after ? JOINER : "");
  strcat(drawn + *lead + (end - start), close);
  return drawn;
}
