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
  Value v_Circle = zx_import("../../../../modules/gdx/geometry.c", "Circle");
  zx_set(api, "Circle", v_Circle);
  zxv_export("Circle", v_Circle, "any");
  Value v_Ellipse = zx_import("../../../../modules/gdx/geometry.c", "Ellipse");
  zx_set(api, "Ellipse", v_Ellipse);
  zxv_export("Ellipse", v_Ellipse, "any");
  Value v_GridPoint3 = zx_import("../../../../modules/gdx/geometry.c", "GridPoint3");
  zx_set(api, "GridPoint3", v_GridPoint3);
  zxv_export("GridPoint3", v_GridPoint3, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; Circle: any; Ellipse: any; "
             "GridPoint3: any }");
}
