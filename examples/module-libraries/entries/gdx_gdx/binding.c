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
  Value v_Rectangle = zx_import("../../../../modules/gdx/gdx.c", "Rectangle");
  zx_set(api, "Rectangle", v_Rectangle);
  zxv_export("Rectangle", v_Rectangle, "any");
  Value v_Vector2 = zx_import("../../../../modules/gdx/gdx.c", "Vector2");
  zx_set(api, "Vector2", v_Vector2);
  zxv_export("Vector2", v_Vector2, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; Rectangle: any; Vector2: any }");
}
