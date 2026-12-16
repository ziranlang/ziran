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
  Value _fixture_mesh_inputs_ts_provider =
      zx_import("../../mesh-inputs.ts", "provider");
  zx_set(api, "_fixture_mesh_inputs_ts_provider", _fixture_mesh_inputs_ts_provider);
  zxv_export("_fixture_mesh_inputs_ts_provider", _fixture_mesh_inputs_ts_provider,
             "any");
  Value v_createDevice =
      zx_import("../../../../modules/mesh/device.ts", "createDevice");
  zx_set(api, "createDevice", v_createDevice);
  zxv_export("createDevice", v_createDevice, "any");
  Value v_readDeviceSettings =
      zx_import("../../../../modules/mesh/device.ts", "readDeviceSettings");
  zx_set(api, "readDeviceSettings", v_readDeviceSettings);
  zxv_export("readDeviceSettings", v_readDeviceSettings, "any");
  Value v_writeDeviceSettings =
      zx_import("../../../../modules/mesh/device.ts", "writeDeviceSettings");
  zx_set(api, "writeDeviceSettings", v_writeDeviceSettings);
  zxv_export("writeDeviceSettings", v_writeDeviceSettings, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; createDevice: any; readDeviceSettings: "
      "any; writeDeviceSettings: any; _fixture_mesh_inputs_ts_provider: any }");
}
