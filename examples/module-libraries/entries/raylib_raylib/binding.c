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
  Value v_CheckCollisionRecs =
      zx_import("../../../../modules/raylib/raylib.c", "CheckCollisionRecs");
  zx_set(api, "CheckCollisionRecs", v_CheckCollisionRecs);
  zxv_export("CheckCollisionRecs", v_CheckCollisionRecs, "any");
  Value v_ColorLerpRGBA =
      zx_import("../../../../modules/raylib/raylib.c", "ColorLerpRGBA");
  zx_set(api, "ColorLerpRGBA", v_ColorLerpRGBA);
  zxv_export("ColorLerpRGBA", v_ColorLerpRGBA, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; CheckCollisionRecs: any; "
             "ColorLerpRGBA: any }");
}
