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
  Value v_normalizeTwoFactorCode =
      zx_import("../../../../modules/mesh/auth.ts", "normalizeTwoFactorCode");
  zx_set(api, "normalizeTwoFactorCode", v_normalizeTwoFactorCode);
  zxv_export("normalizeTwoFactorCode", v_normalizeTwoFactorCode, "any");
  Value v_twoFactorCode =
      zx_import("../../../../modules/mesh/auth.ts", "twoFactorCode");
  zx_set(api, "twoFactorCode", v_twoFactorCode);
  zxv_export("twoFactorCode", v_twoFactorCode, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; normalizeTwoFactorCode: any; "
             "twoFactorCode: any }");
}
