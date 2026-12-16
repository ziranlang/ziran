#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "HMAC", zx_import("../../../../modules/python/hmac.c", "HMAC"));
  zx_set(api, "compare_digest",
         zx_import("../../../../modules/python/hmac.c", "compare_digest"));
  zxv_export("Library", api, "{ HMAC: any; compare_digest: any }");
}
