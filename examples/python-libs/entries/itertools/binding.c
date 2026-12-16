#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "combinations",
         zx_import("../../../../modules/python-itertools/itertools.c", "combinations"));
  zxv_export("Library", api, "{ combinations: any }");
}
