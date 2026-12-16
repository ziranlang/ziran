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
  Value v_newBackupPassword =
      zx_import("../../../../modules/mesh/passphrase.ts", "newBackupPassword");
  zx_set(api, "newBackupPassword", v_newBackupPassword);
  zxv_export("newBackupPassword", v_newBackupPassword, "any");
  Value v_validPasswordText =
      zx_import("../../../../modules/mesh/passphrase.ts", "validPasswordText");
  zx_set(api, "validPasswordText", v_validPasswordText);
  zxv_export("validPasswordText", v_validPasswordText, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; newBackupPassword: any; "
             "validPasswordText: any }");
}
