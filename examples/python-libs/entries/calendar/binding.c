#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "isleap", zx_import("ziran/python-datetime/calendar", "isleap"));
  zx_set(api, "weekday", zx_import("ziran/python-datetime/calendar", "weekday"));
  zxv_export("Library", api);
}
