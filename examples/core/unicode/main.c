#include <zx.h>

int main(void) {
  Value transform = zx_import("ziran/text/standards.c", "transform");
  Value boundaries = zx_import("ziran/text/standards.c", "boundaries");
  Value order = zx_import("ziran/text/standards.c", "visualOrder");
  zxv_print(zx_call(transform, zxv_string("Straße"), zxv_number(4)));
  zxv_print(zx_call(transform, zxv_string("Å"), zxv_number(1)));
  zxv_print(zx_get(zx_call(boundaries, zxv_string("ÅB"), zxv_number(0)), 1));
  zxv_print(zx_get(zx_call(order, zxv_string("אב"), zxv_number(-1)), 0));
  return 0;
}
