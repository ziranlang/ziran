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
  Value _fixture_mesh_inputs_ts_randomSource =
      zx_import("../../mesh-inputs.ts", "randomSource");
  zx_set(api, "_fixture_mesh_inputs_ts_randomSource",
         _fixture_mesh_inputs_ts_randomSource);
  zxv_export("_fixture_mesh_inputs_ts_randomSource",
             _fixture_mesh_inputs_ts_randomSource, "any");
  Value _fixture_mesh_inputs_ts_storage = zx_import("../../mesh-inputs.ts", "storage");
  zx_set(api, "_fixture_mesh_inputs_ts_storage", _fixture_mesh_inputs_ts_storage);
  zxv_export("_fixture_mesh_inputs_ts_storage", _fixture_mesh_inputs_ts_storage, "any");
  zx_set(api, "_sleep", zx_import("../../../../modules/process/process.ts", "sleep"));
  zxv_export("_sleep", zx_get(api, "_sleep"), "(milliseconds: number) => boolean");
  Value v_clientIdentity =
      zx_import("../../../../modules/mesh/client-id.ts", "clientIdentity");
  zx_set(api, "clientIdentity", v_clientIdentity);
  zxv_export("clientIdentity", v_clientIdentity, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; _sleep(milliseconds: number): "
             "boolean; clientIdentity: any; _fixture_mesh_inputs_ts_randomSource: any; "
             "_fixture_mesh_inputs_ts_storage: any }");
}
