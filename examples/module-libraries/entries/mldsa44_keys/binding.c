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
  Value v_generate = zx_import("../../../../modules/mldsa44/keys.ts", "generate");
  zx_set(api, "generate", v_generate);
  zxv_export("generate", v_generate, "any");
  Value v_publicKey = zx_import("../../../../modules/mldsa44/keys.ts", "publicKey");
  zx_set(api, "publicKey", v_publicKey);
  zxv_export("publicKey", v_publicKey, "any");
  Value v_sign = zx_import("../../../../modules/mldsa44/keys.ts", "sign");
  zx_set(api, "sign", v_sign);
  zxv_export("sign", v_sign, "any");
  Value v_verify = zx_import("../../../../modules/mldsa44/keys.ts", "verify");
  zx_set(api, "verify", v_verify);
  zxv_export("verify", v_verify, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; generate: any; publicKey: any; "
             "sign: any; verify: any }");
}
