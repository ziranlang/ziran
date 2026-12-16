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
  Value _fixture_image_inputs_ts_avifResource =
      zx_import("../../image-inputs.ts", "avifResource");
  zx_set(api, "_fixture_image_inputs_ts_avifResource",
         _fixture_image_inputs_ts_avifResource);
  zxv_export("_fixture_image_inputs_ts_avifResource",
             _fixture_image_inputs_ts_avifResource, "any");
  Value v_decode = zx_import("../../../../modules/avif/avif.ts", "decode");
  zx_set(api, "decode", v_decode);
  zxv_export("decode", v_decode, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; decode: any; "
             "_fixture_image_inputs_ts_avifResource: any }");
}
