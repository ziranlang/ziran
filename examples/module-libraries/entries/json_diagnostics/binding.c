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
  Value v_pointerTokens = zx_import("ziran/json/diagnostics", "pointerTokens");
  zx_set(api, "pointerTokens", v_pointerTokens);
  zxv_export("pointerTokens", v_pointerTokens);
  Value v_validate = zx_import("ziran/json/diagnostics", "validate");
  zx_set(api, "validate", v_validate);
  zxv_export("validate", v_validate);
  zxv_export("Library", api);
}
