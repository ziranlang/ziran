#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "fill", zx_import("ziran/python-string/textwrap", "fill"));
  zxv_export("Library", api);
}
