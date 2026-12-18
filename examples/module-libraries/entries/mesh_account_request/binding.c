#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value _fixture_mesh_inputs_ts_options = zx_import("../../mesh-inputs.ts", "options");
  zx_set(api, "_fixture_mesh_inputs_ts_options", _fixture_mesh_inputs_ts_options);
  zxv_export("_fixture_mesh_inputs_ts_options", _fixture_mesh_inputs_ts_options);
  Value _fixture_mesh_inputs_ts_transport =
      zx_import("../../mesh-inputs.ts", "transport");
  zx_set(api, "_fixture_mesh_inputs_ts_transport", _fixture_mesh_inputs_ts_transport);
  zxv_export("_fixture_mesh_inputs_ts_transport", _fixture_mesh_inputs_ts_transport);
  Value v_startAccountRequest =
      zx_import("../../../../modules/mesh/account-request.ts", "startAccountRequest");
  zx_set(api, "startAccountRequest", v_startAccountRequest);
  zxv_export("startAccountRequest", v_startAccountRequest);
  zxv_export("Library", api);
}
