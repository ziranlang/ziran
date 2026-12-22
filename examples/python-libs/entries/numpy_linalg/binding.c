#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "det", zx_import("ziran/numpy/numpy_linalg", "det"));
  zxv_export("Library", api);
}
