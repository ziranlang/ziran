/* Compile with src/ui/text_layout.c, src/ui/bidi.c and src/ui/text_input.c, run from
 * the root. Compares the caret, clicks and selections in mixed text with those that
 * bidi_carets.mjs recorded from Chromium. */
#include "ui/bidi.h"
#include "ui/text_layout.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { CELL = 12 };

/* Every letter takes a cell. The marks for the direction and U+200D take none. */
int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *text) {
  (void)font;
  (void)size;
  (void)weight;
  (void)italic;
  (void)spacing;
  int width = 0;
  for (; *text; text++) {
    if (!strncmp(text, "\xe2\x80", 2)) {
      text += 2;
    } else {
      width += ((unsigned char)*text & 0xc0) != 0x80 ? CELL : 0;
    }
  }
  return width;
}

/* The byte at which character NUMBER begins. */
static size_t byte_of(const char *text, long number) {
  size_t at = 0;
  while (number || ((unsigned char)text[at] & 0xc0) == 0x80) {
    at++;
    number -= ((unsigned char)text[at] & 0xc0) != 0x80;
  }
  return at;
}

static int selects(TextLayout *layout, size_t from, size_t to, int cell) {
  size_t count;
  const TextPiece *pieces = text_layout_row_pieces(layout, 0, &count);
  for (size_t i = 0; i < count; i++) {
    const size_t start = from > pieces[i].start ? from : pieces[i].start;
    const size_t end = to < pieces[i].end ? to : pieces[i].end;
    int width;
    if (start < end) {
      const int x = text_layout_span(layout, &pieces[i], start, end, &width);
      if (cell * CELL >= x && cell * CELL < x + width) {
        return 1;
      }
    }
  }
  return 0;
}

int main(void) {
  char line[4096];
  int lines = 0, wrong = 0;
  FILE *file = fopen("tests/ui/bidi_carets.txt", "r");
  assert(file);
  while (fgets(line, sizeof line, file)) {
    if (*line == '#') {
      continue;
    }
    char *part[5], *at = line;
    for (int i = 0; i < 5; i++) {
      part[i] = at;
      at += strcspn(at, "|\n");
      *at++ = 0;
    }
    const char *text = part[1];
    TextLayout layout;
    text_layout_init(&layout, text, 1000, 0, (TextFont){0});
    text_layout_direct(&layout,
                       !strcmp(part[0], "auto")  ? BIDI_AUTO
                       : !strcmp(part[0], "rtl") ? BIDI_RTL
                                                 : BIDI_LTR,
                       NULL, 0);
    long number = 0;
    for (char *next = strtok(part[2], " "); next; next = strtok(NULL, " "), number++) {
      const int cell = text_layout_caret(&layout, 0, byte_of(text, number)) / CELL;
      if (cell != atoi(next)) {
        printf("%s: caret %ld in cell %d, Chromium %s\n", text, number, cell, next);
        wrong++;
      }
    }
    int half = 0, upstream;
    for (char *next = strtok(part[3], " "); next; next = strtok(NULL, " "), half++) {
      const size_t found = text_layout_hit(&layout, 0, half * CELL / 2 + 2, &upstream);
      if (found != byte_of(text, atoi(next))) {
        printf("%s: click %d at byte %zu, Chromium at character %s\n", text, half,
               found, next);
        wrong++;
      }
    }
    for (char *next = strtok(part[4], " "); next; next = strtok(NULL, " ")) {
      const long from = strtol(next, &next, 10), to = strtol(next + 1, &next, 10);
      for (int cell = 0; next[cell]; cell++) {
        if (selects(&layout, byte_of(text, from), byte_of(text, to), cell) !=
            (next[cell] == 'x')) {
          printf("%s: %ld to %ld differs in cell %d\n", text, from, to, cell);
          wrong++;
        }
      }
    }
    text_layout_dispose(&layout);
    lines++;
  }
  fclose(file);
  printf("%s %d mixed texts: %d places differ from Chromium\n", wrong ? "FAIL" : "PASS",
         lines, wrong);
  return wrong != 0;
}
