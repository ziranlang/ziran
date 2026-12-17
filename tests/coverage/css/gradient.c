#include "../../../src/ui/css/gradient.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
  if (argc != 6) {
    return 2;
  }
  CssGradient gradient, before;
  memset(&gradient, 0x5a, sizeof gradient);
  before = gradient;
  CssNumericContext context = {16, 16, 1000, 760, 0};
  if (!css_gradient_read(argv[1], NULL, NULL, &context, &gradient)) {
    printf("{\"valid\":false,\"unchanged\":%s}\n",
           !memcmp(&before, &gradient, sizeof gradient) ? "true" : "false");
    return 0;
  }
  CssGradientPaint paint;
  if (!css_gradient_prepare(&gradient, strtod(argv[2], NULL), strtod(argv[3], NULL),
                            &paint)) {
    return 3;
  }
  uint32_t color =
      css_gradient_sample(&paint, strtod(argv[4], NULL), strtod(argv[5], NULL));
  printf("{\"valid\":true,\"rgb\":[%u,%u,%u],\"alpha\":%u,\"stops\":%u}\n",
         (color >> 16) & 255, (color >> 8) & 255, color & 255, color >> 24,
         gradient.count);
  return 0;
}
