#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "normpath", zx_import("ziran/python-pathlib/os_path", "normpath"));
  zxv_export("Library", api);
}
