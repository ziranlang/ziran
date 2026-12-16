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
  Value v_chacha20 = zx_import("../../../../modules/crypto/chacha20.ts", "chacha20");
  zx_set(api, "chacha20", v_chacha20);
  zxv_export("chacha20", v_chacha20, "any");
  Value v_chacha20Block =
      zx_import("../../../../modules/crypto/chacha20.ts", "chacha20Block");
  zx_set(api, "chacha20Block", v_chacha20Block);
  zxv_export("chacha20Block", v_chacha20Block, "any");
  Value v_hchacha20 = zx_import("../../../../modules/crypto/chacha20.ts", "hchacha20");
  zx_set(api, "hchacha20", v_hchacha20);
  zxv_export("hchacha20", v_hchacha20, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; chacha20: any; chacha20Block: any; "
             "hchacha20: any }");
}
