#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "adopt", zx_import("../../../../modules/python/dictionary.c", "adopt"));
  zx_set(api, "create", zx_import("../../../../modules/python/dictionary.c", "create"));
  zx_set(api, "mapping",
         zx_import("../../../../modules/python/dictionary.c", "mapping"));
  zxv_export("Library", api, "{ adopt: any; create: any; mapping: any }");
}
