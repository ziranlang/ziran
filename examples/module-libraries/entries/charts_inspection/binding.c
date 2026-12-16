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
  Value v_clearInspection =
      zx_import("../../../../modules/charts/inspection.ts", "clearInspection");
  zx_set(api, "clearInspection", v_clearInspection);
  zxv_export("clearInspection", v_clearInspection, "any");
  Value v_inspectChart =
      zx_import("../../../../modules/charts/inspection.ts", "inspectChart");
  zx_set(api, "inspectChart", v_inspectChart);
  zxv_export("inspectChart", v_inspectChart, "any");
  Value v_inspection =
      zx_import("../../../../modules/charts/inspection.ts", "inspection");
  zx_set(api, "inspection", v_inspection);
  zxv_export("inspection", v_inspection, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; clearInspection: any; inspectChart: "
             "any; inspection: any }");
}
