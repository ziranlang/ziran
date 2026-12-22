#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "HMAC", zx_import("ziran/python/hmac", "HMAC"));
  zx_set(api, "compare_digest", zx_import("ziran/python/hmac", "compare_digest"));
  zxv_export("Library", api);
}
