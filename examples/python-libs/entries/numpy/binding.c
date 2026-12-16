#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "array", zx_import("../../../../modules/numpy/numpy.c", "array"));
  zx_set(api, "matmul", zx_import("../../../../modules/numpy/numpy.c", "matmul"));
  zxv_export("Library", api, "{ array: any; matmul: any }");
}
