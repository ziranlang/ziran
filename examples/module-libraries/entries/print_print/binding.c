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
  Value _fixture_print_inputs_ts_printInputs =
      zx_import("../../print-inputs.ts", "printInputs");
  zx_set(api, "_fixture_print_inputs_ts_printInputs",
         _fixture_print_inputs_ts_printInputs);
  zxv_export("_fixture_print_inputs_ts_printInputs",
             _fixture_print_inputs_ts_printInputs);
  Value v_previewBookSide = zx_import("ziran/print/print", "previewBookSide");
  zx_set(api, "previewBookSide", v_previewBookSide);
  zxv_export("previewBookSide", v_previewBookSide);
  zxv_export("Library", api);
}
