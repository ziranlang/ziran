#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "Queue", zx_import("ziran/python-collections/queue", "Queue"));
  zxv_export("Library", api);
}
