#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "choice", zx_import("ziran/python-random/secrets", "choice"));
  zx_set(api, "compare_digest",
         zx_import("ziran/python-random/secrets", "compare_digest"));
  zx_set(api, "randbelow", zx_import("ziran/python-random/secrets", "randbelow"));
  zx_set(api, "token_hex", zx_import("ziran/python-random/secrets", "token_hex"));
  zx_set(api, "token_urlsafe",
         zx_import("ziran/python-random/secrets", "token_urlsafe"));
  zxv_export("Library", api);
}
