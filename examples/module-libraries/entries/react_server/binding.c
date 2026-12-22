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
  Value _fixture_______modules_react_jsx_runtime_c_jsx =
      zx_import("../../../../modules/react/jsx-runtime.c", "jsx");
  zx_set(api, "_fixture_______modules_react_jsx_runtime_c_jsx",
         _fixture_______modules_react_jsx_runtime_c_jsx);
  zxv_export("_fixture_______modules_react_jsx_runtime_c_jsx",
             _fixture_______modules_react_jsx_runtime_c_jsx);
  Value v_renderToStaticMarkup =
      zx_import("../../../../modules/react/server.c", "renderToStaticMarkup");
  zx_set(api, "renderToStaticMarkup", v_renderToStaticMarkup);
  zxv_export("renderToStaticMarkup", v_renderToStaticMarkup);
  Value v_renderToString =
      zx_import("../../../../modules/react/server.c", "renderToString");
  zx_set(api, "renderToString", v_renderToString);
  zxv_export("renderToString", v_renderToString);
  zxv_export("Library", api);
}
