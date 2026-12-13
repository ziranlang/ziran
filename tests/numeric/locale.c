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
