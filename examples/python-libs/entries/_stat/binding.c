#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "S_IMODE", zx_import("ziran/python-pathlib/stat", "S_IMODE"));
  zx_set(api, "S_ISDIR", zx_import("ziran/python-pathlib/stat", "S_ISDIR"));
  zxv_export("Library", api);
}
