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
  Value v_createHash = zx_import("../../../../modules/crypto/node.ts", "createHash");
  zx_set(api, "createHash", v_createHash);
  zxv_export("createHash", v_createHash, "any");
  Value v_randomBytes = zx_import("../../../../modules/crypto/node.ts", "randomBytes");
  zx_set(api, "randomBytes", v_randomBytes);
  zxv_export("randomBytes", v_randomBytes, "any");
  Value v_randomUUID = zx_import("../../../../modules/crypto/node.ts", "randomUUID");
  zx_set(api, "randomUUID", v_randomUUID);
  zxv_export("randomUUID", v_randomUUID, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; createHash: any; randomBytes: any; "
             "randomUUID: any }");
}
