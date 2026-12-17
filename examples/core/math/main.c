#include <zx.h>

int main(void) {
  Value plan = zx_import("../../../modules/math/range.c", "plan");
  int samples[] = {10, 20, 30, 40, 50, 60};
  Value range = zx_call(plan, 6, -2);
  int count = (int)zx_number(zx_get(range, "count"));
  int first = (int)zx_number(zx_get(range, "first"));
  int step = (int)zx_number(zx_get(range, "step"));
  for (int i = 0; i < count; i++) {
    zxv_print(zx(samples[first + i * step]));
  }
  return 0;
}
