#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "choice",
         zx_import("../../../../modules/python-random/secrets.c", "choice"));
  zx_set(api, "compare_digest",
         zx_import("../../../../modules/python-random/secrets.c", "compare_digest"));
  zx_set(api, "randbelow",
         zx_import("../../../../modules/python-random/secrets.c", "randbelow"));
  zx_set(api, "token_hex",
         zx_import("../../../../modules/python-random/secrets.c", "token_hex"));
  zx_set(api, "token_urlsafe",
         zx_import("../../../../modules/python-random/secrets.c", "token_urlsafe"));
  zxv_export("Library", api,
             "{ choice: any; compare_digest: any; randbelow: any; token_hex: any; "
             "token_urlsafe: any }");
}
