/* Compile with src/ui/text_layout.c, src/ui/bidi.c and src/ui/text_input.c, run from
 * the root.
 * Each line of line_breaks.txt has a text three times, with a broken bar where
 * Chromium 156 may end a line: word-break normal, break-all and keep-all. */
#include "ui/text_layout.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Every character is one cell wide. */
int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *text) {
  (void)font;
  (void)size;
  (void)weight;
  (void)italic;
  (void)spacing;
  int width = 0;
  for (; *text; text++) {
    width += ((unsigned char)*text & 0xc0) != 0x80;
  }
  return width;
}

/* What Chromium 156 makes of texts with `text-wrap-style: balance` in a box so many
 * letters wide. */
static const struct {
  int width;
  const char *lines;
} balanced[] = {{30, "The quick brown fox jumps over \xc2\xa6"
                     "the lazy dog and runs away"},
                {24, "one two three four \xc2\xa6"
                     "five six seven eight \xc2\xa6"
                     "nine ten eleven twelve"},
                {18, "aaaa bbbb \xc2\xa6"
                     "cccccccccccc dd \xc2\xa6"
                     "e ffffff gggg"},
                {22, "Short words with a \xc2\xa6"
                     "verylongwordthatfillsaline \xc2\xa6"
                     "here"},
                {14, "Hello balanced \xc2\xa6"
                     "world"},
                {9, "a b c d \xc2\xa6"
                    "e f g h \xc2\xa6"
                    "i j k l \xc2\xa6"
                    "m n o p"}};

/* The text with a bar at every line start. */
static const char *broken(const char *text, int width, TextBreakMode mode) {
  static char shown[4096];
  TextLayout layout;
  size_t used = 0;
  text_layout_init_cached(&layout, text, width, mode, (TextFont){0}, NULL, 0);
  for (size_t i = 0; i < layout.count; i++) {
    TextLine line = layout.lines[i];
    used += (size_t)snprintf(shown + used, sizeof shown - used, "%s%.*s",
                             i ? "\xc2\xa6" : "", (int)(line.end - line.start),
                             text + line.start);
  }
  text_layout_dispose(&layout);
  return shown;
}

static int differ(const char *want, const char *got) {
  if (strcmp(want, got)) {
    fprintf(stderr, "Chromium %s\nZiran    %s\n", want, got);
    return 1;
  }
  return 0;
}

int main(void) {
  static const TextBreakMode modes[] = {TEXT_WRAP | TEXT_KEEP_WORDS,
                                        TEXT_WRAP | TEXT_KEEP_WORDS | TEXT_BREAK_ALL,
                                        TEXT_WRAP | TEXT_KEEP_WORDS | TEXT_KEEP_ALL};
  char row[4096];
  int texts = 0, wrong = 0;
  FILE *file = fopen("tests/ui/line_breaks.txt", "rb");
  assert(file);
  while (fgets(row, sizeof row, file)) {
    char *want = strtok(row, "\t\n");
    for (int i = 0; i < 3; i++, want = strtok(NULL, "\t\n")) {
      char text[4096];
      size_t used = 0;
      assert(want);
      for (const char *s = want; *s; s++) {
        if (!strncmp(s, "\xc2\xa6", 2)) {
          s++;
        } else {
          text[used++] = *s;
        }
      }
      text[used] = 0;
      wrong += differ(want, broken(text, 0, modes[i]));
    }
    texts++;
  }
  fclose(file);
  const TextBreakMode normal = modes[0];
  for (size_t i = 0; i < sizeof balanced / sizeof *balanced; i++) {
    char text[128];
    size_t used = 0;
    for (const char *s = balanced[i].lines; *s; s++) {
      if (!strncmp(s, "\xc2\xa6", 2)) {
        s++;
      } else {
        text[used++] = *s;
      }
    }
    text[used] = 0;
    wrong += differ(balanced[i].lines,
                    broken(text, balanced[i].width, normal | TEXT_BALANCE));
  }
  const TextFont font = {0};
  wrong += differ("a \xc2\xa6Unbreakable \xc2\xa6"
                  "bc",
                  broken("a Unbreakable bc", 5, normal));
  wrong += differ("a \xc2\xa6Unbre\xc2\xa6"
                  "akabl\xc2\xa6"
                  "e bc",
                  broken("a Unbreakable bc", 5, TEXT_WRAP));
  /* A mark stays on its letter, however narrow the line. */
  wrong += differ("e\xcc\x81\xc2\xa6x", broken("e\xcc\x81x", 1, TEXT_WRAP));
  assert(text_layout_minimum("a Unbreakable bc", normal, font, NULL, 0) == 11);
  assert(text_layout_minimum("a Unbreakable bc", TEXT_WRAP, font, NULL, 0) == 1);
  assert(text_layout_minimum("a Unbreakable bc", TEXT_SINGLE_LINE, font, NULL, 0) ==
         16);
  assert(text_layout_minimum("a bc\nd", TEXT_HARD_BREAKS, font, NULL, 0) == 4);
  /* "b" is a box of 7 cells in the line. */
  const TextRun runs[] = {{2, font, 0, 0, 0}, {3, font, 0, 0, 7}, {4, font, 0, 0, 0}};
  assert(text_layout_minimum("a bc", TEXT_SINGLE_LINE, font, runs, 3) == 10);
  printf("line breaks: %d texts, %d differences\n", texts, wrong);
  return wrong != 0;
}
