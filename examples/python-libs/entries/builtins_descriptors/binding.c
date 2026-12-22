#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "classmethod", zx_import("ziran/python/descriptors", "classmethod"));
  zx_set(api, "property", zx_import("ziran/python/descriptors", "property"));
  zx_set(api, "staticmethod", zx_import("ziran/python/descriptors", "staticmethod"));
  zxv_export("Library", api);
}
