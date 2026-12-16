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
  Value _fixture_mesh_inputs_ts_transport =
      zx_import("../../mesh-inputs.ts", "transport");
  zx_set(api, "_fixture_mesh_inputs_ts_transport", _fixture_mesh_inputs_ts_transport);
  zxv_export("_fixture_mesh_inputs_ts_transport", _fixture_mesh_inputs_ts_transport,
             "any");
  Value v_startBlobReadAuthorization =
      zx_import("../../../../modules/mesh/blob.ts", "startBlobReadAuthorization");
  zx_set(api, "startBlobReadAuthorization", v_startBlobReadAuthorization);
  zxv_export("startBlobReadAuthorization", v_startBlobReadAuthorization, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; startBlobReadAuthorization: any; "
      "_fixture_mesh_inputs_ts_options: any; _fixture_mesh_inputs_ts_transport: any }");
}
