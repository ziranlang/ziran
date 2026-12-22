#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_passwordName =
      zx_import("../../../../modules/mesh/password.ts", "passwordName");
  zx_set(api, "passwordName", v_passwordName);
  zxv_export("passwordName", v_passwordName);
  Value v_passwordProof =
      zx_import("../../../../modules/mesh/password.ts", "passwordProof");
  zx_set(api, "passwordProof", v_passwordProof);
  zxv_export("passwordProof", v_passwordProof);
  Value v_passwordText =
      zx_import("../../../../modules/mesh/password.ts", "passwordText");
  zx_set(api, "passwordText", v_passwordText);
  zxv_export("passwordText", v_passwordText);
  zxv_export("Library", api);
}
