#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "reader", zx_import("ziran/python-csv/csv", "reader"));
  zxv_export("Library", api);
}
