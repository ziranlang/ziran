#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "normpath",
         zx_import("../../../../modules/python-pathlib/os_path.c", "normpath"));
  zxv_export("Library", api, "{ normpath: any }");
}
