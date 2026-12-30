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
  int frame;           /* The TextFrame around it, counted from 1, or 0. */
} TextRun;

/* An element that sets the direction of its text: the BidiType that opens it, and the
 * frame around it. */
typedef struct {
  int around;
  unsigned char opens;
} TextFrame;

/* A part of a line that runs in one direction in one font. */
typedef struct {
  size_t start, end;
  int x;     /* From the left end of the line. */
  int width; /* -1 until text_layout_piece_width() measures it. */
  int rtl;
  unsigned char level;
} TextPiece;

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
  /* The level of each byte and of the end, with the direction of its paragraph in the
   * highest bit. NULL while everything runs from left to right. */
  unsigned char *levels;
  int forced; /* Something turns letters round, which stand closer or wider then. */
  TextPiece *pieces, one; /* A line of a single piece needs no more room. */
  size_t piece_count, piece_capacity;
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
  TEXT_KEEP_ALL = 16,  /* word-break: keep-all */
  TEXT_BALANCE = 32    /* text-wrap-style: balance */
} TextBreakMode;

/* Reuses line offsets for identical rendered text, metrics and wrap width. */
/* Breaks LAYOUT, which has WIDTH, again so that its lines are about as long as each
 * other. It keeps their number. */
void text_layout_balance(TextLayout *, int width, TextBreakMode mode);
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

/* Whether a text runs in one direction from left to right without any order to find. */
int text_layout_plain(const char *, size_t length);
/* The direction of the first letter, or BIDI_AUTO without one. */
int text_first_direction(const char *, size_t length);
/* Sets the direction, one of BIDI_LTR, BIDI_RTL and BIDI_AUTO, after the lines are
 * known. FRAMES are those of the runs, and WHOLE is the one around the whole text. */
void text_layout_direct(TextLayout *, int direction, const TextFrame *frames,
                        int whole);
/* Whether the paragraph of a line runs from right to left. */
int text_layout_rtl(const TextLayout *, size_t row);
/* Whether the character at OFFSET does. */
int text_layout_turns(const TextLayout *, size_t offset);
/* The parts of the text from START to END from left to right. The spaces from SHOWN to
 * END hang over the end of the line. The parts stay until the next call. */
const TextPiece *text_layout_pieces(TextLayout *, size_t start, size_t shown,
                                    size_t end, size_t *count);
/* The parts of a whole line. The spaces at which it wrapped hang over its end. */
const TextPiece *text_layout_row_pieces(TextLayout *, size_t row, size_t *count);
int text_layout_piece_width(TextLayout *, const TextPiece *);
/* The part of PIECE from START to END: how far it is from the left end of the line. */
int text_layout_span(TextLayout *, const TextPiece *, size_t start, size_t end,
                     int *width);
/* The width of a line without the spaces that hang over its end. */
int text_layout_row_width(TextLayout *, size_t row);
/* How far the caret is from the left end of its line. */
int text_layout_caret(TextLayout *, size_t row, size_t offset);
/* A copy of the text from START to END that every platform draws in the direction of
 * its piece and with the forms that its letters have in the whole word. LEAD receives
 * how many bytes stand in front of it. */
char *text_layout_drawn(const TextLayout *, size_t start, size_t end, int rtl,
                        size_t *lead);
/* The width of the first LENGTH bytes of a longer text, as they look in it. */
int text_part_width(TextFont, const char *, size_t length);
#endif
