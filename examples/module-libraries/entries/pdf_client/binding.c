#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value _fixture_pdf_inputs_ts_pdfInput = zx_import("../../pdf-inputs.ts", "pdfInput");
  zx_set(api, "_fixture_pdf_inputs_ts_pdfInput", _fixture_pdf_inputs_ts_pdfInput);
  zxv_export("_fixture_pdf_inputs_ts_pdfInput", _fixture_pdf_inputs_ts_pdfInput);
  Value v_readObject = zx_import("ziran/pdf/client", "readObject");
  zx_set(api, "readObject", v_readObject);
  zxv_export("readObject", v_readObject);
  Value v_readPage = zx_import("ziran/pdf/client", "readPage");
  zx_set(api, "readPage", v_readPage);
  zxv_export("readPage", v_readPage);
  zxv_export("Library", api);
}
