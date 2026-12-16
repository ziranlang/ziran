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
  Value _fixture_mesh_inputs_ts_newKeys = zx_import("../../mesh-inputs.ts", "newKeys");
  zx_set(api, "_fixture_mesh_inputs_ts_newKeys", _fixture_mesh_inputs_ts_newKeys);
  zxv_export("_fixture_mesh_inputs_ts_newKeys", _fixture_mesh_inputs_ts_newKeys, "any");
  Value _fixture_mesh_inputs_ts_provider =
      zx_import("../../mesh-inputs.ts", "provider");
  zx_set(api, "_fixture_mesh_inputs_ts_provider", _fixture_mesh_inputs_ts_provider);
  zxv_export("_fixture_mesh_inputs_ts_provider", _fixture_mesh_inputs_ts_provider,
             "any");
  Value v_readRecovery =
      zx_import("../../../../modules/mesh/recovery.ts", "readRecovery");
  zx_set(api, "readRecovery", v_readRecovery);
  zxv_export("readRecovery", v_readRecovery, "any");
  Value v_writeRecovery =
      zx_import("../../../../modules/mesh/recovery.ts", "writeRecovery");
  zx_set(api, "writeRecovery", v_writeRecovery);
  zxv_export("writeRecovery", v_writeRecovery, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; readRecovery: any; writeRecovery: any; "
      "_fixture_mesh_inputs_ts_newKeys: any; _fixture_mesh_inputs_ts_provider: any }");
}
