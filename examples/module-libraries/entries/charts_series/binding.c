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
  Value v_segmentDistance =
      zx_import("../../../../modules/charts/series.ts", "segmentDistance");
  zx_set(api, "segmentDistance", v_segmentDistance);
  zxv_export("segmentDistance", v_segmentDistance, "any");
  Value v_seriesX = zx_import("../../../../modules/charts/series.ts", "seriesX");
  zx_set(api, "seriesX", v_seriesX);
  zxv_export("seriesX", v_seriesX, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; segmentDistance: any; seriesX: any }");
}
