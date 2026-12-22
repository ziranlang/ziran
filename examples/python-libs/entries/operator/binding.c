#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "itemgetter", zx_import("ziran/python-itertools/operator", "itemgetter"));
  zx_set(api, "mul", zx_import("ziran/python-itertools/operator", "mul"));
  zxv_export("Library", api);
}
