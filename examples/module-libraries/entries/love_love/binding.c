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
  Value v_data = zx_import("../../../../modules/love/love.ts", "data");
  zx_set(api, "data", v_data);
  zxv_export("data", v_data, "any");
  Value v_math = zx_import("../../../../modules/love/love.ts", "math");
  zx_set(api, "math", v_math);
  zxv_export("math", v_math, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; data: any; math: any }");
}
