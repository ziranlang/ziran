#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "formatter_field_name_split",
         zx_import("ziran/python-string/formatter", "formatter_field_name_split"));
  zxv_export("Library", api);
}
