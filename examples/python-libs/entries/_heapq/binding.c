#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "heapify", zx_import("ziran/python-collections/heapq", "heapify"));
  zx_set(api, "heappop", zx_import("ziran/python-collections/heapq", "heappop"));
  zxv_export("Library", api);
}
