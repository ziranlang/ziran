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
  Value _fixture_javascript_realm_ts_reflectNamespace =
      zx_import("../../javascript-realm.ts", "reflectNamespace");
  zx_set(api, "_fixture_javascript_realm_ts_reflectNamespace",
         _fixture_javascript_realm_ts_reflectNamespace);
  zxv_export("_fixture_javascript_realm_ts_reflectNamespace",
             _fixture_javascript_realm_ts_reflectNamespace);
  Value v_getReflect =
      zx_import("../../../../modules/javascript/reflect.c", "getReflect");
  zx_set(api, "getReflect", v_getReflect);
  zxv_export("getReflect", v_getReflect);
  zxv_export("Library", api);
}
