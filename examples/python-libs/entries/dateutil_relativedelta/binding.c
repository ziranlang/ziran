#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_dateutil", zx_import("ziran/python-datetime/datetime", "_dateutil"));
  zx_set(api, "date", zx_import("ziran/python-datetime/datetime", "date"));
  zxv_export("Library", api);
}
