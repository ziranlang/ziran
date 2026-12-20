#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "character",
         zx_import("../../../../modules/python/string_methods.c", "character"));
  zx_set(api, "characters",
         zx_import("../../../../modules/python/string_methods.c", "characters"));
  zx_set(api, "compare",
         zx_import("../../../../modules/python/string_methods.c", "compare"));
  zx_set(api, "method",
         zx_import("../../../../modules/python/string_methods.c", "method"));
  zx_set(api, "ordinal",
         zx_import("../../../../modules/python/string_methods.c", "ordinal"));
  zx_set(api, "scalarLength",
         zx_import("../../../../modules/python/string_methods.c", "scalarLength"));
  zxv_export("Library", api);
}
