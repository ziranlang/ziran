#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "calcsize", zx_import("ziran/python-struct/struct", "calcsize"));
  zx_set(api, "pack", zx_import("ziran/python-struct/struct", "pack"));
  zx_set(api, "unpack", zx_import("ziran/python-struct/struct", "unpack"));
  zxv_export("Library", api);
}
