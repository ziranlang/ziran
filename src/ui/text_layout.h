#ifndef ZIRAN_TEXT_LAYOUT_H
#define ZIRAN_TEXT_LAYOUT_H
#include <stddef.h>

typedef struct {
  int font;
  float size;
  int weight, italic;
  float spacing;
} TextFont;

typedef struct {
  size_t start, end, next;
} TextLine;

typedef struct {
  size_t end;
  TextFont font;
  unsigned long color;
  unsigned decoration; /* 1 underline, 2 strike; metrics remain unchanged. */
  int box_width;       /* A single inline object replaces this run's UTF-8 scalar. */
} TextRun;

typedef struct {
  const char *text;
  char *scratch;
  size_t length, count, capacity;
  int first_advance;
  TextLine *lines;
  TextLine first; /* Single-line layouts point here and stay at their init address. */
  TextFont font;
  const TextRun *runs;
  size_t run_count;
} TextLayout;

/* Byte offsets stay on UTF-8 code points. next includes a hard line break. */
int text_font_width(TextFont, const char *);
void text_layout_init(TextLayout *, const char *, int width, int multiline, TextFont);
/* Runs partition the text in byte order and are borrowed for the layout lifetime. */
void text_layout_init_runs(TextLayout *, const char *, int width, int multiline,
                           TextFont, const TextRun *, size_t run_count);

/* TEXT_WRAP splits a word that is too long for a line; the bits after it change that.
 */
typedef enum {
  TEXT_SINGLE_LINE,
  TEXT_HARD_BREAKS,
  TEXT_WRAP,
  TEXT_KEEP_WORDS = 4, /* A word that is too long sticks out of the line. */
  TEXT_BREAK_ALL = 8,  /* word-break: break-all */
  TEXT_KEEP_ALL = 16   /* word-break: keep-all */
} TextBreakMode;

/* Reuses line offsets for identical rendered text, metrics and wrap width. */
void text_layout_init_cached(TextLayout *, const char *, int width, TextBreakMode mode,
                             TextFont, const TextRun *, size_t run_count);
void text_layout_init_flow(TextLayout *, const char *, int width, TextBreakMode mode,
                           TextFont, const TextRun *, size_t run_count,
                           int first_advance);
/* The narrowest width that holds every piece no line can break. */
int text_layout_minimum(const char *, TextBreakMode mode, TextFont, const TextRun *,
                        size_t run_count);
void text_layout_clear_cache(void);
size_t text_layout_run(const TextLayout *, size_t offset);
void text_layout_dispose(TextLayout *);
int text_layout_width(TextLayout *, size_t start, size_t end);
size_t text_layout_row(const TextLayout *, size_t offset, int upstream);
size_t text_layout_hit(TextLayout *, size_t row, int x, int *upstream);
#endif
