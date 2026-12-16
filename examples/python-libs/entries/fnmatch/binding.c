#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "filter",
         zx_import("../../../../modules/python-pathlib/fnmatch.c", "filter"));
  zxv_export("Library", api, "{ filter: any }");
}
