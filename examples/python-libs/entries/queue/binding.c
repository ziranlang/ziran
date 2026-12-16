#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "Queue",
         zx_import("../../../../modules/python-collections/queue.c", "Queue"));
  zxv_export("Library", api, "{ Queue: any }");
}
