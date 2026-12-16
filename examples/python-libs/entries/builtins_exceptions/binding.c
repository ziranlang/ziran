#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "types", zx_import("../../../../modules/python/exceptions.c", "types"));
  zxv_export("Library", api, "{ types: any }");
}
