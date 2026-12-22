#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "write_error", zx_import("ziran/python/system", "write_error"));
  zxv_export("Library", api);
}
