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
  Value _fixture_document_inputs_ts_calculations =
      zx_import("../../document-inputs.ts", "calculations");
  zx_set(api, "_fixture_document_inputs_ts_calculations",
         _fixture_document_inputs_ts_calculations);
  zxv_export("_fixture_document_inputs_ts_calculations",
             _fixture_document_inputs_ts_calculations, "any");
  Value v_createCsvDocument =
      zx_import("../../../../modules/gnumeric/document.c", "createCsvDocument");
  zx_set(api, "createCsvDocument", v_createCsvDocument);
  zxv_export("createCsvDocument", v_createCsvDocument, "any");
  Value v_createDocument =
      zx_import("../../../../modules/gnumeric/document.c", "createDocument");
  zx_set(api, "createDocument", v_createDocument);
  zxv_export("createDocument", v_createDocument, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; createCsvDocument: any; "
             "createDocument: any; _fixture_document_inputs_ts_calculations: any }");
}
