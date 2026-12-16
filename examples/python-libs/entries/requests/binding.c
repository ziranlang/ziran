#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "Request",
         zx_import("../../../../modules/requests/requests.c", "Request"));
  zx_set(api, "codes", zx_import("../../../../modules/requests/requests.c", "codes"));
  zxv_export("Library", api, "{ Request: any; codes: any }");
}
