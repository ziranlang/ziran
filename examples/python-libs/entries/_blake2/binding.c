#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "BLAKE2B_MAX_DIGEST_SIZE",
         zx_import("ziran/python/blake2", "BLAKE2B_MAX_DIGEST_SIZE"));
  zx_set(api, "BLAKE2S_SALT_SIZE",
         zx_import("ziran/python/blake2", "BLAKE2S_SALT_SIZE"));
  zx_set(api, "blake2b", zx_import("ziran/python/blake2", "blake2b"));
  zx_set(api, "blake2s", zx_import("ziran/python/blake2", "blake2s"));
  zxv_export("Library", api);
}
