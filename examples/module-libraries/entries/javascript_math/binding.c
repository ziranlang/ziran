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
  Value _fixture_javascript_realm_ts_iteratorKey =
      zx_import("../../javascript-realm.ts", "iteratorKey");
  zx_set(api, "_fixture_javascript_realm_ts_iteratorKey",
         _fixture_javascript_realm_ts_iteratorKey);
  zxv_export("_fixture_javascript_realm_ts_iteratorKey",
             _fixture_javascript_realm_ts_iteratorKey);
  Value _fixture_javascript_realm_ts_mathNamespace =
      zx_import("../../javascript-realm.ts", "mathNamespace");
  zx_set(api, "_fixture_javascript_realm_ts_mathNamespace",
         _fixture_javascript_realm_ts_mathNamespace);
  zxv_export("_fixture_javascript_realm_ts_mathNamespace",
             _fixture_javascript_realm_ts_mathNamespace);
  Value _fixture_javascript_realm_ts_numbers =
      zx_import("../../javascript-realm.ts", "numbers");
  zx_set(api, "_fixture_javascript_realm_ts_numbers",
         _fixture_javascript_realm_ts_numbers);
  zxv_export("_fixture_javascript_realm_ts_numbers",
             _fixture_javascript_realm_ts_numbers);
  Value v_createSumPrecise =
      zx_import("../../../../modules/javascript/math.c", "createSumPrecise");
  zx_set(api, "createSumPrecise", v_createSumPrecise);
  zxv_export("createSumPrecise", v_createSumPrecise);
  Value v_getMath = zx_import("../../../../modules/javascript/math.c", "getMath");
  zx_set(api, "getMath", v_getMath);
  zxv_export("getMath", v_getMath);
  zxv_export("Library", api);
}
