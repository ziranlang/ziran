#include <zx.h>

int main(void) {
  Value rgb = zx_import("../../../modules/color/rgb.ts", "rgb");
  zxv_print(zx_call(rgb, 255, 0, 128));
  return 0;
}
