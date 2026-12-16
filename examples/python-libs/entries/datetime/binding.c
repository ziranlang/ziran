#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "datetime",
         zx_import("../../../../modules/python-datetime/datetime.c", "datetime"));
  zxv_export("Library", api, "{ datetime: any }");
}
