#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "partial", zx_import("ziran/python-itertools/functools", "partial"));
  zxv_export("Library", api);
}
