#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "det", zx_import("../../../../modules/numpy/numpy_linalg.c", "det"));
  zxv_export("Library", api, "{ det: any }");
}
