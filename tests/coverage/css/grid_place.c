#include "../../../src/ui/css/grid.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
  if (argc < 4 || (argc - 4) % 4 || (argc - 4) / 4 > 128) {
    return 2;
  }
  CssGridItem items[128] = {0}, before[128];
  unsigned count = (argc - 4) / 4, columns = atoi(argv[1]), rows = atoi(argv[2]);
  unsigned original_columns = columns, original_rows = rows;
  for (unsigned i = 0; i < count; i++) {
    if (!css_grid_line(argv[4 + i * 4], &items[i].column[0]) ||
        !css_grid_line(argv[5 + i * 4], &items[i].column[1]) ||
        !css_grid_line(argv[6 + i * 4], &items[i].row[0]) ||
        !css_grid_line(argv[7 + i * 4], &items[i].row[1])) {
      puts("{\"valid\":false,\"unchanged\":true}");
      return 0;
    }
  }
  memcpy(before, items, sizeof items);
  if (!css_grid_place(items, count, &columns, &rows, atoi(argv[3]))) {
    printf("{\"valid\":false,\"unchanged\":%s}\n",
           !memcmp(before, items, sizeof items) && columns == original_columns &&
                   rows == original_rows
               ? "true"
               : "false");
    return 0;
  }
  printf("{\"valid\":true,\"columns\":%u,\"rows\":%u,\"items\":[", columns, rows);
  for (unsigned i = 0; i < count; i++) {
    printf("%s[%u,%u,%u,%u]", i ? "," : "", items[i].x, items[i].y, items[i].width,
           items[i].height);
  }
  puts("]}");
  return 0;
}
