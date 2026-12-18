#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_equalIgnoringCase =
      zx_import("../../../../modules/text/ascii.c", "equalIgnoringCase");
  zx_set(api, "equalIgnoringCase", v_equalIgnoringCase);
  zxv_export("equalIgnoringCase", v_equalIgnoringCase);
  Value v_integer = zx_import("../../../../modules/text/ascii.c", "integer");
  zx_set(api, "integer", v_integer);
  zxv_export("integer", v_integer);
  Value v_trim = zx_import("../../../../modules/text/ascii.c", "trim");
  zx_set(api, "trim", v_trim);
  zxv_export("trim", v_trim);
  zxv_export("Library", api);
}
