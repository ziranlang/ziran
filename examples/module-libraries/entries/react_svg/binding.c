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
  Value v_Polyline = zx_import("../../../../modules/react/svg.c", "Polyline");
  zx_set(api, "Polyline", v_Polyline);
  zxv_export("Polyline", v_Polyline, "any");
  Value v_Svg = zx_import("../../../../modules/react/svg.c", "Svg");
  zx_set(api, "Svg", v_Svg);
  zxv_export("Svg", v_Svg, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; Polyline: any; Svg: any }");
}
