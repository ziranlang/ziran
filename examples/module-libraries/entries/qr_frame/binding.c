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
  Value _fixture_image_inputs_ts_qrImage =
      zx_import("../../image-inputs.ts", "qrImage");
  zx_set(api, "_fixture_image_inputs_ts_qrImage", _fixture_image_inputs_ts_qrImage);
  zxv_export("_fixture_image_inputs_ts_qrImage", _fixture_image_inputs_ts_qrImage);
  Value _fixture_image_inputs_ts_releaseImage =
      zx_import("../../image-inputs.ts", "releaseImage");
  zx_set(api, "_fixture_image_inputs_ts_releaseImage",
         _fixture_image_inputs_ts_releaseImage);
  zxv_export("_fixture_image_inputs_ts_releaseImage",
             _fixture_image_inputs_ts_releaseImage);
  Value v_decodeImage = zx_import("ziran/qr/frame", "decodeImage");
  zx_set(api, "decodeImage", v_decodeImage);
  zxv_export("decodeImage", v_decodeImage);
  zxv_export("Library", api);
}
