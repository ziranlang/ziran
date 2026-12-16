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
  Value _fixture_image_inputs_ts_folderLocation =
      zx_import("../../image-inputs.ts", "folderLocation");
  zx_set(api, "_fixture_image_inputs_ts_folderLocation",
         _fixture_image_inputs_ts_folderLocation);
  zxv_export("_fixture_image_inputs_ts_folderLocation",
             _fixture_image_inputs_ts_folderLocation, "any");
  Value _fixture_image_inputs_ts_parse = zx_import("../../image-inputs.ts", "parse");
  zx_set(api, "_fixture_image_inputs_ts_parse", _fixture_image_inputs_ts_parse);
  zxv_export("_fixture_image_inputs_ts_parse", _fixture_image_inputs_ts_parse, "any");
  Value _fixture_image_inputs_ts_stringify =
      zx_import("../../image-inputs.ts", "stringify");
  zx_set(api, "_fixture_image_inputs_ts_stringify", _fixture_image_inputs_ts_stringify);
  zxv_export("_fixture_image_inputs_ts_stringify", _fixture_image_inputs_ts_stringify,
             "any");
  Value _fixture_image_inputs_ts_waitFolder =
      zx_import("../../image-inputs.ts", "waitFolder");
  zx_set(api, "_fixture_image_inputs_ts_waitFolder",
         _fixture_image_inputs_ts_waitFolder);
  zxv_export("_fixture_image_inputs_ts_waitFolder", _fixture_image_inputs_ts_waitFolder,
             "any");
  Value v_request =
      zx_import("../../../../modules/image-folders/image-folders.ts", "request");
  zx_set(api, "request", v_request);
  zxv_export("request", v_request, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; request: any; "
             "_fixture_image_inputs_ts_folderLocation: any; "
             "_fixture_image_inputs_ts_parse: any; _fixture_image_inputs_ts_stringify: "
             "any; _fixture_image_inputs_ts_waitFolder: any }");
}
