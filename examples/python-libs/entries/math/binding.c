#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "erf", zx_import("ziran/python/special_math", "erf"));
  zx_set(api, "erfc", zx_import("ziran/python/special_math", "erfc"));
  zx_set(api, "fma", zx_import("ziran/python/special_math", "fma"));
  zx_set(api, "gamma", zx_import("ziran/python/special_math", "gamma"));
  zx_set(api, "lgamma", zx_import("ziran/python/special_math", "lgamma"));
  zxv_export("Library", api);
}
