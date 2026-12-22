#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "datetime", zx_import("ziran/python-datetime/datetime", "datetime"));
  zxv_export("Library", api);
}
