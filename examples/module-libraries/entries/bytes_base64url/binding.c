#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_decodeBase64Url =
      zx_import("../../../../modules/bytes/base64url.ts", "decodeBase64Url");
  zx_set(api, "decodeBase64Url", v_decodeBase64Url);
  zxv_export("decodeBase64Url", v_decodeBase64Url);
  Value v_encodeBase64Url =
      zx_import("../../../../modules/bytes/base64url.ts", "encodeBase64Url");
  zx_set(api, "encodeBase64Url", v_encodeBase64Url);
  zxv_export("encodeBase64Url", v_encodeBase64Url);
  zxv_export("Library", api);
}
