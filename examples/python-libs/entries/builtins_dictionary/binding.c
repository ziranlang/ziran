#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "adopt", zx_import("ziran/python/dictionary", "adopt"));
  zx_set(api, "create", zx_import("ziran/python/dictionary", "create"));
  zx_set(api, "mapping", zx_import("ziran/python/dictionary", "mapping"));
  zxv_export("Library", api);
}
