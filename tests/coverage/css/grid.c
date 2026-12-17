#include "../../../src/ui/css/grid.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int contents(const char *text, double *values) {
  unsigned count = 0;
  while (*text) {
    if (count == CSS_GRID_TRACKS) {
      return 0;
    }
    char *end;
    values[count++] = strtod(text, &end);
    if (end == text || (*end && *end != ',')) {
      return 0;
    }
    text = *end ? end + 1 : end;
  }
  return 1;
}

int main(int argc, char **argv) {
  if (argc != 6) {
    return 2;
  }
  CssGridTracks list, before;
  memset(&list, 0x5a, sizeof list);
  before = list;
  CssNumericContext context = {16, 16, 1000, 760, 0};
  if (!css_grid_read(argv[1], &context, &list)) {
    printf("{\"valid\":false,\"unchanged\":%s}\n",
           !memcmp(&list, &before, sizeof list) ? "true" : "false");
    return 0;
  }
  double min[CSS_GRID_TRACKS] = {0}, max[CSS_GRID_TRACKS] = {0};
  double sizes[CSS_GRID_TRACKS];
  if (!contents(argv[4], min) || !contents(argv[5], max)) {
    return 2;
  }
  if (!css_grid_resolve(&list, strtod(argv[2], NULL), strtod(argv[3], NULL), min, max,
                        sizes, CSS_GRID_TRACKS)) {
    return 3;
  }
  printf("{\"valid\":true,\"sizes\":[");
  for (unsigned i = 0; i < list.count; i++) {
    printf("%s%.9g", i ? "," : "", sizes[i]);
  }
  puts("]}");
  return 0;
}
