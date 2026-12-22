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
  Value _fixture_image_inputs_ts_folderLocation =
      zx_import("../../image-inputs.ts", "folderLocation");
  zx_set(api, "_fixture_image_inputs_ts_folderLocation",
         _fixture_image_inputs_ts_folderLocation);
  zxv_export("_fixture_image_inputs_ts_folderLocation",
             _fixture_image_inputs_ts_folderLocation);
  Value _fixture_image_inputs_ts_parse = zx_import("../../image-inputs.ts", "parse");
  zx_set(api, "_fixture_image_inputs_ts_parse", _fixture_image_inputs_ts_parse);
  zxv_export("_fixture_image_inputs_ts_parse", _fixture_image_inputs_ts_parse);
  Value _fixture_image_inputs_ts_stringify =
      zx_import("../../image-inputs.ts", "stringify");
  zx_set(api, "_fixture_image_inputs_ts_stringify", _fixture_image_inputs_ts_stringify);
  zxv_export("_fixture_image_inputs_ts_stringify", _fixture_image_inputs_ts_stringify);
  Value _fixture_image_inputs_ts_waitFolder =
      zx_import("../../image-inputs.ts", "waitFolder");
  zx_set(api, "_fixture_image_inputs_ts_waitFolder",
         _fixture_image_inputs_ts_waitFolder);
  zxv_export("_fixture_image_inputs_ts_waitFolder",
             _fixture_image_inputs_ts_waitFolder);
  Value v_request = zx_import("ziran/image-folders/image-folders", "request");
  zx_set(api, "request", v_request);
  zxv_export("request", v_request);
  zxv_export("Library", api);
}
