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
  Value v_plan = zx_import("../../../../modules/math/range.c", "plan");
  zx_set(api, "plan", v_plan);
  zxv_export("plan", v_plan, "any");
  zxv_export("Library", api, "{ _isUndefined(value: any): boolean; plan: any }");
}
