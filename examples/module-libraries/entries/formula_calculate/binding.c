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
  Value v_calculate = zx_import("ziran/formula/calculate", "calculate");
  zx_set(api, "calculate", v_calculate);
  zxv_export("calculate", v_calculate);
  Value v_calculateArray = zx_import("ziran/formula/calculate", "calculateArray");
  zx_set(api, "calculateArray", v_calculateArray);
  zxv_export("calculateArray", v_calculateArray);
  zxv_export("Library", api);
}
