#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_hmacSha1 = zx_import("../../../../modules/crypto/hmac.ts", "hmacSha1");
  zx_set(api, "hmacSha1", v_hmacSha1);
  zxv_export("hmacSha1", v_hmacSha1);
  Value v_hmacSha256 = zx_import("../../../../modules/crypto/hmac.ts", "hmacSha256");
  zx_set(api, "hmacSha256", v_hmacSha256);
  zxv_export("hmacSha256", v_hmacSha256);
  Value v_hmacSha512 = zx_import("../../../../modules/crypto/hmac.ts", "hmacSha512");
  zx_set(api, "hmacSha512", v_hmacSha512);
  zxv_export("hmacSha512", v_hmacSha512);
  zxv_export("Library", api);
}
