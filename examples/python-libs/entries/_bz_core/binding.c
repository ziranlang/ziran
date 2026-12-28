#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "pack", zx_import("ziran/python-compression/bzip", "pack"));
  zx_set(api, "unpack", zx_import("ziran/python-compression/bzip", "unpack"));
  zxv_export("Library", api);
}
