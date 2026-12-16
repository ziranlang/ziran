#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "BLAKE2B_MAX_DIGEST_SIZE",
         zx_import("../../../../modules/python/blake2.c", "BLAKE2B_MAX_DIGEST_SIZE"));
  zx_set(api, "BLAKE2S_SALT_SIZE",
         zx_import("../../../../modules/python/blake2.c", "BLAKE2S_SALT_SIZE"));
  zx_set(api, "blake2b", zx_import("../../../../modules/python/blake2.c", "blake2b"));
  zx_set(api, "blake2s", zx_import("../../../../modules/python/blake2.c", "blake2s"));
  zxv_export("Library", api,
             "{ BLAKE2B_MAX_DIGEST_SIZE: any; BLAKE2S_SALT_SIZE: any; blake2b: any; "
             "blake2s: any }");
}
