#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "open", zx_import("../../../../modules/python/builtin_io.c", "open"));
  zxv_export("Library", api, "{ open: any }");
}
