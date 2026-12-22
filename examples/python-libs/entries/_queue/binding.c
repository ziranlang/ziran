#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "SimpleQueue",
         zx_import("ziran/python-collections/simple_queue", "SimpleQueue"));
  zxv_export("Library", api);
}
