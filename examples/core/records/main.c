#include <zx.h>

int main(void) {
  Value ordered = zx_import("../../../modules/records/order.ts", "orderedIndices");
  Value names = zx_list("beta", "alpha", "alpha");
  Value order = zx_call(ordered, names);
  zxv_print(zx_get(order, 0));
  zxv_print(zx_get(order, 1));
  zxv_print(zx_get(names, 0));
  return 0;
}
