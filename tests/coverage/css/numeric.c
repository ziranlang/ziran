#include "../../../src/ui/css/numeric.h"
#include <stdio.h>

int main(int argc, char **argv) {
  if (argc != 2) {
    return 2;
  }
  const CssNumericContext context = {16, 16, 1000, 760, 0};
  CssNumeric value;
  if (!css_numeric_read(argv[1], &context, &value)) {
    puts("{\"valid\":false}");
    return 0;
  }
  printf("{\"valid\":true,\"value\":%.17g,\"unit\":%d}\n", value.value, value.unit);
  return 0;
}
