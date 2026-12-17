#include <zx.h>

int main(void) {
  Value recognize = zx_import("../../../modules/ocr/ocr.ts", "recognize");
  Value result = zx_call(recognize, -1);
  zxv_print(zx_get(result, "state"));
  zxv_print(zx_get(result, "reason"));
  return 0;
}
