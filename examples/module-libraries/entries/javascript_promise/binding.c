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
  Value _fixture_javascript_realm_ts_openPromise =
      zx_import("../../javascript-realm.ts", "openPromise");
  zx_set(api, "_fixture_javascript_realm_ts_openPromise",
         _fixture_javascript_realm_ts_openPromise);
  zxv_export("_fixture_javascript_realm_ts_openPromise",
             _fixture_javascript_realm_ts_openPromise);
  Value _fixture_javascript_realm_ts_promiseConstructor =
      zx_import("../../javascript-realm.ts", "promiseConstructor");
  zx_set(api, "_fixture_javascript_realm_ts_promiseConstructor",
         _fixture_javascript_realm_ts_promiseConstructor);
  zxv_export("_fixture_javascript_realm_ts_promiseConstructor",
             _fixture_javascript_realm_ts_promiseConstructor);
  Value v_adopt = zx_import("../../../../modules/javascript/promise.c", "adopt");
  zx_set(api, "adopt", v_adopt);
  zxv_export("adopt", v_adopt);
  Value v_getPromise =
      zx_import("../../../../modules/javascript/promise.c", "getPromise");
  zx_set(api, "getPromise", v_getPromise);
  zxv_export("getPromise", v_getPromise);
  Value v_resolve = zx_import("../../../../modules/javascript/promise.c", "resolve");
  zx_set(api, "resolve", v_resolve);
  zxv_export("resolve", v_resolve);
  zxv_export("Library", api);
}
