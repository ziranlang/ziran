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
  Value v_monthGrid = zx_import("../../../../modules/time/month.ts", "monthGrid");
  zx_set(api, "monthGrid", v_monthGrid);
  zxv_export("monthGrid", v_monthGrid, "any");
  Value v_monthStart = zx_import("../../../../modules/time/month.ts", "monthStart");
  zx_set(api, "monthStart", v_monthStart);
  zxv_export("monthStart", v_monthStart, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; monthGrid: any; monthStart: any }");
}
