#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "Path",
         zx_import("../../../../modules/python-pathlib/pathlib.c", "Path"));
  zxv_export("Library", api, "{ Path: any }");
}
