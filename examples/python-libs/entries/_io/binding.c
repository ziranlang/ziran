#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "StringIO", zx_import("../../../../modules/python-io/io.c", "StringIO"));
  zxv_export("Library", api, "{ StringIO: any }");
}
