#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "isleap",
         zx_import("../../../../modules/python-datetime/calendar.c", "isleap"));
  zx_set(api, "weekday",
         zx_import("../../../../modules/python-datetime/calendar.c", "weekday"));
  zxv_export("Library", api, "{ isleap: any; weekday: any }");
}
