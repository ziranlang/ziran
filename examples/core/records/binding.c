#include <zx.h>

static void zx_module_init(void) {
  Value ordered = zx_import("ziran/records/order.ts", "orderedIndices");
  zxv_export("orderedIndices", ordered);
  Value api = zx_props("orderedIndices", ordered);
  zxv_export("Records", api);
}
