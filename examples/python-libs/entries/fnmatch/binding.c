#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "filter", zx_import("ziran/python-pathlib/fnmatch", "filter"));
  zxv_export("Library", api);
}
