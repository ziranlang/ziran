#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "array", zx_import("ziran/numpy/numpy", "array"));
  zx_set(api, "matmul", zx_import("ziran/numpy/numpy", "matmul"));
  zxv_export("Library", api);
}
