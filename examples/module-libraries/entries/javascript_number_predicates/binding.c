#include <zx.h>
static Value is_undefined(Value value) { return zx_bool(zxv_equal(value, zxv_undefined())); }
static void zx_module_init(void) {
Value api = zx_object();
zx_set(api, "_isUndefined", zxv_callback(is_undefined));
zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
Value v_isFinite = zx_import("ziran/javascript/number-predicates", "isFinite");
zx_set(api, "isFinite", v_isFinite);
zxv_export("isFinite", v_isFinite);
Value v_isNaN = zx_import("ziran/javascript/number-predicates", "isNaN");
zx_set(api, "isNaN", v_isNaN);
zxv_export("isNaN", v_isNaN);
zxv_export("Library", api);
}
