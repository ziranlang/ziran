#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "sha3_256", zx_import("ziran/python/sha3", "sha3_256"));
  zx_set(api, "shake_128", zx_import("ziran/python/sha3", "shake_128"));
  zxv_export("Library", api);
}
