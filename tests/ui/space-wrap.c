/* Compile with src/ui/text_layout.c and src/ui/bidi.c. Use deterministic cell advances
 * so the last word ends at the exact edge regardless of installed system fonts. */
#include "ui/text_layout.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *text) {
  (void)font;
  (void)size;
  (void)weight;
  (void)italic;
  (void)spacing;
  return (int)strlen(text);
}

static void check(const char *text, size_t rows, size_t next) {
  TextLayout layout;
  text_layout_init(&layout, text, 7, 1, (TextFont){0});
  printf("rows=%zu next=%zu\n", layout.count, layout.lines[0].next);
  assert(layout.count == rows && layout.lines[0].next == next);
  assert(text_layout_row(&layout, strlen(text), 0) == rows - 1);
  text_layout_dispose(&layout);
}

int main(void) {
  check("one two", 1, 7);
  check("one two ", 1, 8);
  check("one two   ", 1, 10);
  check("one two x", 2, 8);
  check("one two \n", 2, 9);
  check("one two \r\nx", 2, 10);
  check("one twox", 2, 4);
  check("abcdefgh", 2, 7);
  return 0;
}
