/* Source and protocol numbers use a decimal point whatever the display
 * locale, and converting them leaves that locale in place. Each argument
 * names a candidate comma locale; the first one the system has is used. */
#include <assert.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "numeric_text.h"

static void convert(void) {
  char text[32];
  assert(ascii_strtod("2.5", NULL) == 2.5);

  static const struct {
    const char *text;
    double number;
    const char *rest;
  } numbers[] = {{"1.5em", 1.5, "em"}, {"-0.25px", -0.25, "px"}, {"2.5e1px", 25, "px"},
                 {"1e-2 ", 0.01, " "}, {".5lh", 0.5, "lh"},      {"3,5", 3, ",5"},
                 {"  7%", 7, "%"},     {"auto", 0, "auto"}};

  for (size_t i = 0; i < sizeof numbers / sizeof *numbers; i++) {
    char *rest;
    assert(ascii_strtod(numbers[i].text, &rest) == numbers[i].number);
    assert(!strcmp(rest, numbers[i].rest));
  }
  assert(ascii_snprintf(text, sizeof text, "%.3g %u", 0.502, 7u) == 7);
  assert(!strcmp(text, "0.502 7"));
  ascii_shortest_double(0.1, text, sizeof text);
  assert(!strcmp(text, "0.1"));
}

int main(int argc, char **argv) {
  convert();
  assert(!strcmp(setlocale(LC_NUMERIC, NULL), "C"));
  for (int i = 1; i < argc; i++) {
    if (!setlocale(LC_NUMERIC, argv[i])) {
      continue;
    }
    char *display = strdup(setlocale(LC_NUMERIC, NULL));
    convert();
    assert(!strcmp(setlocale(LC_NUMERIC, NULL), display));
    printf("%s ", display);
    free(display);
    break;
  }
  puts("ok");
  return 0;
}
