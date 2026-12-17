#include <zx.h>

int main(void) {
  Value append = zx_import("../../../modules/statistics/samples.ts", "appendSample");
  Value average = zx_import("../../../modules/statistics/samples.ts", "average100");
  Value samples = zx_list(1, 2, 3);
  zx_call(append, samples, 9, 3);
  zxv_print(zx_get(samples, 0));
  zxv_print(zx_call(average, samples));
  return 0;
}
