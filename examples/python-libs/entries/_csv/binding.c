#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "reader", zx_import("../../../../modules/python-csv/csv.c", "reader"));
  zxv_export("Library", api, "{ reader: any }");
}
