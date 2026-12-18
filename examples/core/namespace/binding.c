#include <zx.h>

static void zx_module_init(void) {
  Value request =
      zx_import("ziran/namespace/namespace.ts", "namespaceRequest");
  Value record = zx_get(zx_import("../../python-libs/values.c", "Values"), "record");
  zxv_export("namespaceRequest", request);
  zxv_export("record", record);
  Value api = zx_props("namespaceRequest", request);
  zxv_export("Namespace", api);
}
