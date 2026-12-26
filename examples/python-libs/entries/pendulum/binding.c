#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_pendulum", zx_import("ziran/python-datetime/datetime", "_pendulum"));
  zxv_export("Library", api);
}
