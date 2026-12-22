#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "StringIO", zx_import("ziran/python-io/io", "StringIO"));
  zxv_export("Library", api);
}
