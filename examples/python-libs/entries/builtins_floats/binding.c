#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "repr", zx_import("../../../../modules/python/floats.c", "repr"));
  zxv_export("Library", api, "{ repr: any }");
}
