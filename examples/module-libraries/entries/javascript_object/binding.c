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
  Value _fixture_javascript_realm_ts_entries =
      zx_import("../../javascript-realm.ts", "entries");
  zx_set(api, "_fixture_javascript_realm_ts_entries",
         _fixture_javascript_realm_ts_entries);
  zxv_export("_fixture_javascript_realm_ts_entries",
             _fixture_javascript_realm_ts_entries);
  Value _fixture_javascript_realm_ts_objectRealm =
      zx_import("../../javascript-realm.ts", "objectRealm");
  zx_set(api, "_fixture_javascript_realm_ts_objectRealm",
         _fixture_javascript_realm_ts_objectRealm);
  zxv_export("_fixture_javascript_realm_ts_objectRealm",
             _fixture_javascript_realm_ts_objectRealm);
  Value v_installObject =
      zx_import("../../../../modules/javascript/object.c", "installObject");
  zx_set(api, "installObject", v_installObject);
  zxv_export("installObject", v_installObject);
  zxv_export("Library", api);
}
