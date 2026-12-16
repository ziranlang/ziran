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
  Value _fixture_image_inputs_ts_qrImage =
      zx_import("../../image-inputs.ts", "qrImage");
  zx_set(api, "_fixture_image_inputs_ts_qrImage", _fixture_image_inputs_ts_qrImage);
  zxv_export("_fixture_image_inputs_ts_qrImage", _fixture_image_inputs_ts_qrImage,
             "any");
  Value _fixture_image_inputs_ts_releaseImage =
      zx_import("../../image-inputs.ts", "releaseImage");
  zx_set(api, "_fixture_image_inputs_ts_releaseImage",
         _fixture_image_inputs_ts_releaseImage);
  zxv_export("_fixture_image_inputs_ts_releaseImage",
             _fixture_image_inputs_ts_releaseImage, "any");
  Value v_decodeImage = zx_import("../../../../modules/qr/frame.ts", "decodeImage");
  zx_set(api, "decodeImage", v_decodeImage);
  zxv_export("decodeImage", v_decodeImage, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; decodeImage: any; "
             "_fixture_image_inputs_ts_qrImage: any; "
             "_fixture_image_inputs_ts_releaseImage: any }");
}
