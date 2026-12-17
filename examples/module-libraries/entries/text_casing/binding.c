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
  Value v_lowercase = zx_import("../../../../modules/text/casing.c", "lowercase");
  zx_set(api, "lowercase", v_lowercase);
  zxv_export("lowercase", v_lowercase, "any");
  Value v_uppercase = zx_import("../../../../modules/text/casing.c", "uppercase");
  zx_set(api, "uppercase", v_uppercase);
  zxv_export("uppercase", v_uppercase, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; lowercase: any; uppercase: any }");
}
