#include <zx.h>

int main(void) {
  Value sha256 = zx_import("../../../modules/crypto/sha256.ts", "sha256");
  zxv_print(zx_call(sha256, "abc"));
  return 0;
}
