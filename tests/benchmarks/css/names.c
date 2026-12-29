/* Isolate property lookup from declaration parsing and style allocation. */
#include "ui/css/internal.h"
#include <stdio.h>
#include <time.h>

static void measure(const char *label, const char *const names[4]) {
  const char *out[4];
  clock_t start = clock();
  for (int i = 0; i < 100000; i++) {
    for (int j = 0; j < 4; j++) {
      out[j] = css_property_name(names[j]);
    }
  }
  double ms = 1000.0 * (clock() - start) / CLOCKS_PER_SEC;
  printf("%s %s %s %s %s %.3f ms\n", label, out[0], out[1], out[2], out[3], ms);
}

int main(void) {
  measure("legacy", (const char *[]){"-webkit-box-align", "-webkit-box-orient",
                                     "-webkit-box-pack", "-webkit-box-flex"});
  measure("geometry",
          (const char *[]){"-webkit-box-sizing", "-webkit-transform",
                           "-WEBKIT-TRANSFORM-ORIGIN", "-webkit-box-shadow"});
  measure("motion", (const char *[]){"-webkit-animation", "-webkit-animation-delay",
                                     "-webkit-animation-name", "-webkit-transition"});
  measure("standard",
          (const char *[]){"box-sizing", "transform", "order", "flex-grow"});
  return 0;
}
