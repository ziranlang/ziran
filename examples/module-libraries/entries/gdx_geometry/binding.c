#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_Circle = zx_import("ziran/gdx/geometry", "Circle");
  zx_set(api, "Circle", v_Circle);
  zxv_export("Circle", v_Circle);
  Value v_Ellipse = zx_import("ziran/gdx/geometry", "Ellipse");
  zx_set(api, "Ellipse", v_Ellipse);
  zxv_export("Ellipse", v_Ellipse);
  Value v_GridPoint2 = zx_import("ziran/gdx/geometry", "GridPoint2");
  zx_set(api, "GridPoint2", v_GridPoint2);
  zxv_export("GridPoint2", v_GridPoint2);
  Value v_GridPoint3 = zx_import("ziran/gdx/geometry", "GridPoint3");
  zx_set(api, "GridPoint3", v_GridPoint3);
  zxv_export("GridPoint3", v_GridPoint3);
  zxv_export("Library", api);
}
