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
  Value v_formatInteger = zx_import("ziran/i18n/decimal", "formatInteger");
  zx_set(api, "formatInteger", v_formatInteger);
  zxv_export("formatInteger", v_formatInteger);
  zxv_export("Library", api);
}
