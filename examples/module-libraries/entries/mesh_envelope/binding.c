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
  Value v_clearEncryptionKeys =
      zx_import("../../../../modules/mesh/envelope.ts", "clearEncryptionKeys");
  zx_set(api, "clearEncryptionKeys", v_clearEncryptionKeys);
  zxv_export("clearEncryptionKeys", v_clearEncryptionKeys, "any");
  Value v_encryptionPublicHex =
      zx_import("../../../../modules/mesh/envelope.ts", "encryptionPublicHex");
  zx_set(api, "encryptionPublicHex", v_encryptionPublicHex);
  zxv_export("encryptionPublicHex", v_encryptionPublicHex, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; clearEncryptionKeys: any; "
             "encryptionPublicHex: any }");
}
