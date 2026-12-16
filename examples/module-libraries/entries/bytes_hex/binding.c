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
  Value v_decodeHex = zx_import("../../../../modules/bytes/hex.ts", "decodeHex");
  zx_set(api, "decodeHex", v_decodeHex);
  zxv_export("decodeHex", v_decodeHex, "any");
  Value v_encodeHex = zx_import("../../../../modules/bytes/hex.ts", "encodeHex");
  zx_set(api, "encodeHex", v_encodeHex);
  zxv_export("encodeHex", v_encodeHex, "any");
  Value v_isHex = zx_import("../../../../modules/bytes/hex.ts", "isHex");
  zx_set(api, "isHex", v_isHex);
  zxv_export("isHex", v_isHex, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; decodeHex: any; encodeHex: any; "
             "isHex: any }");
}
