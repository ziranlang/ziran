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
  Value v_chartY = zx_import("../../../../modules/charts/geometry.ts", "chartY");
  zx_set(api, "chartY", v_chartY);
  zxv_export("chartY", v_chartY, "any");
  Value v_gridPoints =
      zx_import("../../../../modules/charts/geometry.ts", "gridPoints");
  zx_set(api, "gridPoints", v_gridPoints);
  zxv_export("gridPoints", v_gridPoints, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; chartY: any; gridPoints: any }");
}
