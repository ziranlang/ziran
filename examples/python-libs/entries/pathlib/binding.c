#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "Path", zx_import("ziran/python-pathlib/pathlib", "Path"));
  zxv_export("Library", api);
}
