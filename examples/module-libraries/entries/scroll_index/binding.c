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
  Value _fixture_runtime_inputs_ts_bounds =
      zx_import("../../runtime-inputs.ts", "bounds");
  zx_set(api, "_fixture_runtime_inputs_ts_bounds", _fixture_runtime_inputs_ts_bounds);
  zxv_export("_fixture_runtime_inputs_ts_bounds", _fixture_runtime_inputs_ts_bounds,
             "any");
  Value v_scrollBy = zx_import("../../../../modules/scroll/index.ts", "scrollBy");
  zx_set(api, "scrollBy", v_scrollBy);
  zxv_export("scrollBy", v_scrollBy, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; scrollBy: any; "
             "_fixture_runtime_inputs_ts_bounds: any }");
}
