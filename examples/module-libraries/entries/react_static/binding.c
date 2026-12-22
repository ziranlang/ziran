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
  Value _fixture_react_entries_ts_hasPrelude =
      zx_import("../../react-entries.ts", "hasPrelude");
  zx_set(api, "_fixture_react_entries_ts_hasPrelude",
         _fixture_react_entries_ts_hasPrelude);
  zxv_export("_fixture_react_entries_ts_hasPrelude",
             _fixture_react_entries_ts_hasPrelude);
  zx_set(api, "_subscribe", zx_import("../../async-values.c", "subscribe"));
  zxv_export("_subscribe", zx_get(api, "_subscribe"));
  Value v_prerender = zx_import("../../../../modules/react/static.c", "prerender");
  zx_set(api, "prerender", v_prerender);
  zxv_export("prerender", v_prerender);
  zxv_export("Library", api);
}
