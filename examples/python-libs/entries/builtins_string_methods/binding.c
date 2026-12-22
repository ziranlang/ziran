#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "character", zx_import("ziran/python/string_methods", "character"));
  zx_set(api, "characters", zx_import("ziran/python/string_methods", "characters"));
  zx_set(api, "compare", zx_import("ziran/python/string_methods", "compare"));
  zx_set(api, "method", zx_import("ziran/python/string_methods", "method"));
  zx_set(api, "ordinal", zx_import("ziran/python/string_methods", "ordinal"));
  zx_set(api, "scalarLength", zx_import("ziran/python/string_methods", "scalarLength"));
  zxv_export("Library", api);
}
