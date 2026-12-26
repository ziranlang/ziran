#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "ZoneInfo", zx_import("ziran/python-datetime/zoneinfo", "ZoneInfo"));
  zxv_export("Library", api);
}
