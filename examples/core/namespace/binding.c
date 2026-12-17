#include <zx.h>

static void zx_module_init(void) {
  Value request =
      zx_import("../../../modules/namespace/namespace.ts", "namespaceRequest");
  Value record = zx_get(zx_import("../../python-libs/values.c", "Values"), "record");
  zxv_export("namespaceRequest", request, "(req: any) => any");
  zxv_export("record", record, "(...pairs: any[]) => any");
  Value api = zx_props("namespaceRequest", request);
  zxv_export("Namespace", api, "{ namespaceRequest(req: any): any }");
}
