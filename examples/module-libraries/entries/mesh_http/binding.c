#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"), "(value: any) => boolean");
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"),
             "(...pairs: any[]) => any");
  Value _fixture_mesh_inputs_ts_options = zx_import("../../mesh-inputs.ts", "options");
  zx_set(api, "_fixture_mesh_inputs_ts_options", _fixture_mesh_inputs_ts_options);
  zxv_export("_fixture_mesh_inputs_ts_options", _fixture_mesh_inputs_ts_options, "any");
  Value v_login = zx_import("../../../../modules/mesh/http.ts", "login");
  zx_set(api, "login", v_login);
  zxv_export("login", v_login, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; login: any; "
             "_fixture_mesh_inputs_ts_options: any }");
}
