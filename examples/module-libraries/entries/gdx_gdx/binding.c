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
  Value v_GeometryUtils = zx_import("ziran/gdx/gdx", "GeometryUtils");
  zx_set(api, "GeometryUtils", v_GeometryUtils);
  zxv_export("GeometryUtils", v_GeometryUtils);
  Value v_Polygon = zx_import("ziran/gdx/gdx", "Polygon");
  zx_set(api, "Polygon", v_Polygon);
  zxv_export("Polygon", v_Polygon);
  Value v_Polyline = zx_import("ziran/gdx/gdx", "Polyline");
  zx_set(api, "Polyline", v_Polyline);
  zxv_export("Polyline", v_Polyline);
  Value v_Rectangle = zx_import("ziran/gdx/gdx", "Rectangle");
  zx_set(api, "Rectangle", v_Rectangle);
  zxv_export("Rectangle", v_Rectangle);
  Value v_Scaling = zx_import("ziran/gdx/gdx", "Scaling");
  zx_set(api, "Scaling", v_Scaling);
  zxv_export("Scaling", v_Scaling);
  Value v_Vector2 = zx_import("ziran/gdx/gdx", "Vector2");
  zx_set(api, "Vector2", v_Vector2);
  zxv_export("Vector2", v_Vector2);
  zxv_export("Library", api);
}
