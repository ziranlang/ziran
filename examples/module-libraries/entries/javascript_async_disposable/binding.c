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
  Value _fixture_javascript_realm_ts_asyncStackConstructor =
      zx_import("../../javascript-realm.ts", "asyncStackConstructor");
  zx_set(api, "_fixture_javascript_realm_ts_asyncStackConstructor",
         _fixture_javascript_realm_ts_asyncStackConstructor);
  zxv_export("_fixture_javascript_realm_ts_asyncStackConstructor",
             _fixture_javascript_realm_ts_asyncStackConstructor);
  Value v_getAsyncDisposable =
      zx_import("ziran/javascript/async-disposable", "getAsyncDisposable");
  zx_set(api, "getAsyncDisposable", v_getAsyncDisposable);
  zxv_export("getAsyncDisposable", v_getAsyncDisposable);
  zxv_export("Library", api);
}
