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
  Value v_GL20 = zx_import("ziran/gdx/gl", "GL20");
  zx_set(api, "GL20", v_GL20);
  zxv_export("GL20", v_GL20);
  Value v_GL30 = zx_import("ziran/gdx/gl", "GL30");
  zx_set(api, "GL30", v_GL30);
  zxv_export("GL30", v_GL30);
  Value v_GL31 = zx_import("ziran/gdx/gl", "GL31");
  zx_set(api, "GL31", v_GL31);
  zxv_export("GL31", v_GL31);
  Value v_GL32 = zx_import("ziran/gdx/gl", "GL32");
  zx_set(api, "GL32", v_GL32);
  zxv_export("GL32", v_GL32);
  Value v_GLInterceptor = zx_import("ziran/gdx/gl", "GLInterceptor");
  zx_set(api, "GLInterceptor", v_GLInterceptor);
  zxv_export("GLInterceptor", v_GLInterceptor);
  zxv_export("Library", api);
}
