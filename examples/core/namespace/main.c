#include <zx.h>

int main(void) {
  Value request =
      zx_import("../../../modules/namespace/namespace.ts", "namespaceRequest");
  Value result = zx_call(request, zx_props("op", "pwd"));
  if (zxv_truth(zx_get(result, "ok"))) {
    zxv_print(zx_get(result, "cwd"));
  } else {
    zxv_print(zx_get(result, "message"));
  }
  return 0;
}
