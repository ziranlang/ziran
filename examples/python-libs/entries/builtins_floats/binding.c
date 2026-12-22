#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "repr", zx_import("ziran/python/floats", "repr"));
  zxv_export("Library", api);
}
