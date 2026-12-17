#include <zx.h>

int main(void) {
  Value relocate = zx_import("../../../modules/formula/reference.c", "relocate");
  Value shift = zx_import("../../../modules/formula/reference.c", "shiftReferences");
  Value copy = zx_call(relocate, "=A1*$B$2", 2, 1);
  Value edit =
      zx_props("local", zx_bool(1), "rows", zx_bool(1), "start", 0, "count", 1);
  zxv_print(zx_call(shift, copy, "Sales", edit));
  return 0;
}
