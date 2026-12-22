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
  Value _fixture_javascript_realm_ts_fromAsyncFunction =
      zx_import("../../javascript-realm.ts", "fromAsyncFunction");
  zx_set(api, "_fixture_javascript_realm_ts_fromAsyncFunction",
         _fixture_javascript_realm_ts_fromAsyncFunction);
  zxv_export("_fixture_javascript_realm_ts_fromAsyncFunction",
             _fixture_javascript_realm_ts_fromAsyncFunction);
  Value v_getFromAsync = zx_import("ziran/javascript/array-async", "getFromAsync");
  zx_set(api, "getFromAsync", v_getFromAsync);
  zxv_export("getFromAsync", v_getFromAsync);
  zxv_export("Library", api);
}
