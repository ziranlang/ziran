#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_open = zx_import("../../../../modules/crypto/xchacha20-poly1305.ts", "open");
  zx_set(api, "open", v_open);
  zxv_export("open", v_open);
  Value v_seal = zx_import("../../../../modules/crypto/xchacha20-poly1305.ts", "seal");
  zx_set(api, "seal", v_seal);
  zxv_export("seal", v_seal);
  zxv_export("Library", api);
}
