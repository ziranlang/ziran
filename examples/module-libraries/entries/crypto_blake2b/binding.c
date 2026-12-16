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
  Value v_blake2b = zx_import("../../../../modules/crypto/blake2b.ts", "blake2b");
  zx_set(api, "blake2b", v_blake2b);
  zxv_export("blake2b", v_blake2b, "any");
  zxv_export("Library", api, "{ _isUndefined(value: any): boolean; blake2b: any }");
}
