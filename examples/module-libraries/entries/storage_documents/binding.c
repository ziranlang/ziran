#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"), "(value: any) => boolean");
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"),
             "(...pairs: any[]) => any");
  zx_set(api, "_sleep", zx_import("../../../../modules/process/process.ts", "sleep"));
  zxv_export("_sleep", zx_get(api, "_sleep"), "(milliseconds: number) => boolean");
  Value v_documents =
      zx_import("../../../../modules/storage/documents.ts", "documents");
  zx_set(api, "documents", v_documents);
  zxv_export("documents", v_documents, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; _sleep(milliseconds: number): "
             "boolean; documents: any }");
}
