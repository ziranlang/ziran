#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "Counter", zx_import("ziran/python-collections/collections", "Counter"));
  zx_set(api, "deque", zx_import("ziran/python-collections/collections", "deque"));
  zxv_export("Library", api);
}
