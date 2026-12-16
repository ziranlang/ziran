#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "S_IMODE",
         zx_import("../../../../modules/python-pathlib/stat.c", "S_IMODE"));
  zx_set(api, "S_ISDIR",
         zx_import("../../../../modules/python-pathlib/stat.c", "S_ISDIR"));
  zxv_export("Library", api, "{ S_IMODE: any; S_ISDIR: any }");
}
