#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "write_error",
         zx_import("../../../../modules/python/system.c", "write_error"));
  zxv_export("Library", api, "{ write_error: any }");
}
