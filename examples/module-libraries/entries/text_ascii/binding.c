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
  Value v_equalIgnoringCase =
      zx_import("../../../../modules/text/ascii.c", "equalIgnoringCase");
  zx_set(api, "equalIgnoringCase", v_equalIgnoringCase);
  zxv_export("equalIgnoringCase", v_equalIgnoringCase, "any");
  Value v_integer = zx_import("../../../../modules/text/ascii.c", "integer");
  zx_set(api, "integer", v_integer);
  zxv_export("integer", v_integer, "any");
  Value v_trim = zx_import("../../../../modules/text/ascii.c", "trim");
  zx_set(api, "trim", v_trim);
  zxv_export("trim", v_trim, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; equalIgnoringCase: any; integer: "
             "any; trim: any }");
}
