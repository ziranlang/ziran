#include <zx.h>
static Value is_undefined(Value value) { return zx_bool(zxv_equal(value, zxv_undefined())); }
static void zx_module_init(void) {
Value api = zx_object();
zx_set(api, "_isUndefined", zxv_callback(is_undefined));
zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
Value _fixture_javascript_realm_ts_entries = zx_import("../../javascript-realm.ts", "entries");
zx_set(api, "_fixture_javascript_realm_ts_entries", _fixture_javascript_realm_ts_entries);
zxv_export("_fixture_javascript_realm_ts_entries", _fixture_javascript_realm_ts_entries);
Value _fixture_javascript_realm_ts_objectRealm = zx_import("../../javascript-realm.ts", "objectRealm");
zx_set(api, "_fixture_javascript_realm_ts_objectRealm", _fixture_javascript_realm_ts_objectRealm);
zxv_export("_fixture_javascript_realm_ts_objectRealm", _fixture_javascript_realm_ts_objectRealm);
Value v_installFromEntries = zx_import("ziran/javascript/object", "installFromEntries");
zx_set(api, "installFromEntries", v_installFromEntries);
zxv_export("installFromEntries", v_installFromEntries);
Value v_installHasOwn = zx_import("ziran/javascript/object", "installHasOwn");
zx_set(api, "installHasOwn", v_installHasOwn);
zxv_export("installHasOwn", v_installHasOwn);
Value v_installSameValue = zx_import("ziran/javascript/object", "installSameValue");
zx_set(api, "installSameValue", v_installSameValue);
zxv_export("installSameValue", v_installSameValue);
zxv_export("Library", api);
}
