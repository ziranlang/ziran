#include "../../../src/ui/css/color.h"
#include <stdio.h>

int main(int argc, char **argv) {
  if (argc != 2) {
    return 2;
  }
  unsigned rgb = 0, alpha = 0;
  const Style style = {.color = 0x123456, .flags = STYLE_COLOR};
  int accepted = css_color(argv[1], &style, NULL, &rgb, &alpha);
  printf("{\"accepted\":%s,\"rgb\":[%u,%u,%u],\"alpha\":%u}\n",
         accepted ? "true" : "false", rgb >> 16, (rgb >> 8) & 255, rgb & 255, alpha);
  return 0;
}
