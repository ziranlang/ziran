#include <zx.h>

int main(void) {
  Value encode = zx_import("../../../modules/qr/encode.ts", "encode");
  Value code = zx_call(encode, "Ziran core", "M");
  if (zxv_truth(zx_get(code, "ok"))) {
    zxv_print(zx_get(code, "size"));
    zxv_print(zx(zx_length(zx_get(code, "modules"))));
  } else {
    zxv_print(zx_get(code, "error"));
  }
  return 0;
}
