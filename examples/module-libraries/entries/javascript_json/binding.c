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
  Value _fixture_javascript_realm_ts_jsonNamespace =
      zx_import("../../javascript-realm.ts", "jsonNamespace");
  zx_set(api, "_fixture_javascript_realm_ts_jsonNamespace",
         _fixture_javascript_realm_ts_jsonNamespace);
  zxv_export("_fixture_javascript_realm_ts_jsonNamespace",
             _fixture_javascript_realm_ts_jsonNamespace);
  Value v_getJSON = zx_import("../../../../modules/javascript/json.c", "getJSON");
  zx_set(api, "getJSON", v_getJSON);
  zxv_export("getJSON", v_getJSON);
  Value v_parseSafe = zx_import("../../../../modules/javascript/json.c", "parseSafe");
  zx_set(api, "parseSafe", v_parseSafe);
  zxv_export("parseSafe", v_parseSafe);
  Value v_stringifyValue =
      zx_import("../../../../modules/javascript/json.c", "stringifyValue");
  zx_set(api, "stringifyValue", v_stringifyValue);
  zxv_export("stringifyValue", v_stringifyValue);
  zxv_export("Library", api);
}
