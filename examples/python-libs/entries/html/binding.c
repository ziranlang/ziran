#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "escape", zx_import("ziran/python-html/html", "escape"));
  zxv_export("Library", api);
}
