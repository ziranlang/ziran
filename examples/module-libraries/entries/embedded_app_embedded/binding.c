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
  Value _fixture_host_inputs_ts_embeddedPath =
      zx_import("../../host-inputs.ts", "embeddedPath");
  zx_set(api, "_fixture_host_inputs_ts_embeddedPath",
         _fixture_host_inputs_ts_embeddedPath);
  zxv_export("_fixture_host_inputs_ts_embeddedPath",
             _fixture_host_inputs_ts_embeddedPath);
  zx_set(api, "_cell", zx_import("../../state.c", "cell"));
  zxv_export("_cell", zx_get(api, "_cell"));
  Value v_openEmbeddedFile =
      zx_import("ziran/embedded-app/embedded", "openEmbeddedFile");
  zx_set(api, "openEmbeddedFile", v_openEmbeddedFile);
  zxv_export("openEmbeddedFile", v_openEmbeddedFile);
  zxv_export("Library", api);
}
