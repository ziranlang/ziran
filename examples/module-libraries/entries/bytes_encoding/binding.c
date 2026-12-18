#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_TextDecoder =
      zx_import("../../../../modules/bytes/encoding.c", "TextDecoder");
  zx_set(api, "TextDecoder", v_TextDecoder);
  zxv_export("TextDecoder", v_TextDecoder);
  Value v_TextEncoder =
      zx_import("../../../../modules/bytes/encoding.c", "TextEncoder");
  zx_set(api, "TextEncoder", v_TextEncoder);
  zxv_export("TextEncoder", v_TextEncoder);
  Value v_decodeUtf16 =
      zx_import("../../../../modules/bytes/encoding.c", "decodeUtf16");
  zx_set(api, "decodeUtf16", v_decodeUtf16);
  zxv_export("decodeUtf16", v_decodeUtf16);
  Value v_decodeUtf32 =
      zx_import("../../../../modules/bytes/encoding.c", "decodeUtf32");
  zx_set(api, "decodeUtf32", v_decodeUtf32);
  zxv_export("decodeUtf32", v_decodeUtf32);
  zxv_export("Library", api);
}
