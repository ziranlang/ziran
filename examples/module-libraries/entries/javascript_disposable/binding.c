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
  Value _fixture_javascript_realm_ts_stackConstructor =
      zx_import("../../javascript-realm.ts", "stackConstructor");
  zx_set(api, "_fixture_javascript_realm_ts_stackConstructor",
         _fixture_javascript_realm_ts_stackConstructor);
  zxv_export("_fixture_javascript_realm_ts_stackConstructor",
             _fixture_javascript_realm_ts_stackConstructor);
  Value v_getDisposable = zx_import("ziran/javascript/disposable", "getDisposable");
  zx_set(api, "getDisposable", v_getDisposable);
  zxv_export("getDisposable", v_getDisposable);
  zxv_export("Library", api);
}
