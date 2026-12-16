#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "classmethod",
         zx_import("../../../../modules/python/descriptors.c", "classmethod"));
  zx_set(api, "property",
         zx_import("../../../../modules/python/descriptors.c", "property"));
  zx_set(api, "staticmethod",
         zx_import("../../../../modules/python/descriptors.c", "staticmethod"));
  zxv_export("Library", api, "{ classmethod: any; property: any; staticmethod: any }");
}
