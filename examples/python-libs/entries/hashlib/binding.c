#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "sha256", zx_import("ziran/python/hashlib", "sha256"));
  zxv_export("Library", api);
}
