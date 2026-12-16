#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "heapify",
         zx_import("../../../../modules/python-collections/heapq.c", "heapify"));
  zx_set(api, "heappop",
         zx_import("../../../../modules/python-collections/heapq.c", "heappop"));
  zxv_export("Library", api, "{ heapify: any; heappop: any }");
}
