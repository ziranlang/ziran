#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_byteLength = zx_import("../../../../modules/text/utf8.c", "byteLength");
  zx_set(api, "byteLength", v_byteLength);
  zxv_export("byteLength", v_byteLength);
  Value v_decodeUtf8 = zx_import("../../../../modules/text/utf8.c", "decodeUtf8");
  zx_set(api, "decodeUtf8", v_decodeUtf8);
  zxv_export("decodeUtf8", v_decodeUtf8);
  Value v_displayWidth = zx_import("../../../../modules/text/utf8.c", "displayWidth");
  zx_set(api, "displayWidth", v_displayWidth);
  zxv_export("displayWidth", v_displayWidth);
  Value v_encodeUtf8 = zx_import("../../../../modules/text/utf8.c", "encodeUtf8");
  zx_set(api, "encodeUtf8", v_encodeUtf8);
  zxv_export("encodeUtf8", v_encodeUtf8);
  zxv_export("Library", api);
}
