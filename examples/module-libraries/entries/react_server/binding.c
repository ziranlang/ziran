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
  Value _fixture_ziran_react_jsx_runtime_jsx =
      zx_import("ziran/react/jsx-runtime", "jsx");
  zx_set(api, "_fixture_ziran_react_jsx_runtime_jsx",
         _fixture_ziran_react_jsx_runtime_jsx);
  zxv_export("_fixture_ziran_react_jsx_runtime_jsx",
             _fixture_ziran_react_jsx_runtime_jsx);
  Value v_renderToStaticMarkup =
      zx_import("ziran/react/server", "renderToStaticMarkup");
  zx_set(api, "renderToStaticMarkup", v_renderToStaticMarkup);
  zxv_export("renderToStaticMarkup", v_renderToStaticMarkup);
  Value v_renderToString = zx_import("ziran/react/server", "renderToString");
  zx_set(api, "renderToString", v_renderToString);
  zxv_export("renderToString", v_renderToString);
  zxv_export("Library", api);
}
