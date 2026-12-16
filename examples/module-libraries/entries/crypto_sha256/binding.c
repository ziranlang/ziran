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
  Value v_digestSha256 =
      zx_import("../../../../modules/crypto/sha256.ts", "digestSha256");
  zx_set(api, "digestSha256", v_digestSha256);
  zxv_export("digestSha256", v_digestSha256, "any");
  Value v_sha256 = zx_import("../../../../modules/crypto/sha256.ts", "sha256");
  zx_set(api, "sha256", v_sha256);
  zxv_export("sha256", v_sha256, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; digestSha256: any; sha256: any }");
}
