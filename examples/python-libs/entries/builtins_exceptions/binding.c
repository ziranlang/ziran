#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "types", zx_import("ziran/python/exceptions", "types"));
  zxv_export("Library", api);
}
