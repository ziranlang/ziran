/* Compile with src/ui/text_layout.c, src/ui/bidi.c and src/ui/text_input.c, run from
 * the root.
 * The word around a place, with and without a dictionary of the system. */
#include "ui/text_input.h"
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

static const char *word(const char *value, const char *inside) {
  static char found[64];
  TextInput input = {.value = (char *)value};
  size_t start, end;
  text_input_unit(&input, (size_t)(strstr(value, inside) - value), TEXT_INPUT_WORD,
                  &start, &end);
  memcpy(found, value + start, end - start);
  found[end - start] = 0;
  return found;
}

static int second(const char *value, size_t cursor, size_t *start, size_t *end) {
  (void)value;
  *start = cursor < 9 ? 0 : 9;
  *end = cursor < 9 ? 9 : 24;
  return 1;
}

int main(void) {
  assert(!strcmp(word("see caf\u00e9 here", "f"), "caf\u00e9"));
  assert(!strcmp(word("see caf\u00e9 here", " here"), " "));
  const char *thai = "\u0e44\u0e17\u0e22\u0e41\u0e25\u0e19\u0e14\u0e4c ok";
  assert(!strcmp(word(thai, "\u0e25"),
                 "\u0e44\u0e17\u0e22\u0e41\u0e25\u0e19\u0e14\u0e4c"));
  text_input_dictionary = second;
  assert(!strcmp(word(thai, "\u0e25"), "\u0e41\u0e25\u0e19\u0e14\u0e4c"));
  assert(!strcmp(word(thai, "\u0e17"), "\u0e44\u0e17\u0e22"));
  assert(!strcmp(word(thai, "ok"), "ok"));
  puts("PASS words: accents, spaces, Thai without and with a dictionary");
}
