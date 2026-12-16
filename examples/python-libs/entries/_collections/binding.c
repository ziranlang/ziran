#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "Counter",
         zx_import("../../../../modules/python-collections/collections.c", "Counter"));
  zx_set(api, "deque",
         zx_import("../../../../modules/python-collections/collections.c", "deque"));
  zxv_export("Library", api, "{ Counter: any; deque: any }");
}
