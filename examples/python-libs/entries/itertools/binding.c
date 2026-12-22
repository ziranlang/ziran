#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "combinations",
         zx_import("ziran/python-itertools/itertools", "combinations"));
  zxv_export("Library", api);
}
