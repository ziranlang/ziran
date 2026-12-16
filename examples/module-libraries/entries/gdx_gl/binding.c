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
  Value v_GL20 = zx_import("../../../../modules/gdx/gl.c", "GL20");
  zx_set(api, "GL20", v_GL20);
  zxv_export("GL20", v_GL20, "any");
  Value v_GL30 = zx_import("../../../../modules/gdx/gl.c", "GL30");
  zx_set(api, "GL30", v_GL30);
  zxv_export("GL30", v_GL30, "any");
  Value v_GL31 = zx_import("../../../../modules/gdx/gl.c", "GL31");
  zx_set(api, "GL31", v_GL31);
  zxv_export("GL31", v_GL31, "any");
  Value v_GL32 = zx_import("../../../../modules/gdx/gl.c", "GL32");
  zx_set(api, "GL32", v_GL32);
  zxv_export("GL32", v_GL32, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; GL20: any; GL30: any; GL31: any; "
             "GL32: any }");
}
