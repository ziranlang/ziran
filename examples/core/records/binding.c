#include <zx.h>

static void zx_module_init(void) {
  Value ordered = zx_import("../../../modules/records/order.ts", "orderedIndices");
  zxv_export("orderedIndices", ordered, "(keys: any) => any");
  Value api = zx_props("orderedIndices", ordered);
  zxv_export("Records", api, "{ orderedIndices(keys: any): any }");
}
