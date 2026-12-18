#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_cleanse = zx_import("../../../../modules/oqs/keys.c", "cleanse");
  zx_set(api, "cleanse", v_cleanse);
  zxv_export("cleanse", v_cleanse);
  Value v_mlDsa44KeyPair =
      zx_import("../../../../modules/oqs/keys.c", "mlDsa44KeyPair");
  zx_set(api, "mlDsa44KeyPair", v_mlDsa44KeyPair);
  zxv_export("mlDsa44KeyPair", v_mlDsa44KeyPair);
  Value v_mlDsa44Sign = zx_import("../../../../modules/oqs/keys.c", "mlDsa44Sign");
  zx_set(api, "mlDsa44Sign", v_mlDsa44Sign);
  zxv_export("mlDsa44Sign", v_mlDsa44Sign);
  Value v_mlDsa44Verify = zx_import("../../../../modules/oqs/keys.c", "mlDsa44Verify");
  zx_set(api, "mlDsa44Verify", v_mlDsa44Verify);
  zxv_export("mlDsa44Verify", v_mlDsa44Verify);
  Value v_mlKem768Decapsulate =
      zx_import("../../../../modules/oqs/keys.c", "mlKem768Decapsulate");
  zx_set(api, "mlKem768Decapsulate", v_mlKem768Decapsulate);
  zxv_export("mlKem768Decapsulate", v_mlKem768Decapsulate);
  Value v_mlKem768Encapsulate =
      zx_import("../../../../modules/oqs/keys.c", "mlKem768Encapsulate");
  zx_set(api, "mlKem768Encapsulate", v_mlKem768Encapsulate);
  zxv_export("mlKem768Encapsulate", v_mlKem768Encapsulate);
  Value v_mlKem768KeyPair =
      zx_import("../../../../modules/oqs/keys.c", "mlKem768KeyPair");
  zx_set(api, "mlKem768KeyPair", v_mlKem768KeyPair);
  zxv_export("mlKem768KeyPair", v_mlKem768KeyPair);
  Value v_randomBytes = zx_import("../../../../modules/oqs/keys.c", "randomBytes");
  zx_set(api, "randomBytes", v_randomBytes);
  zxv_export("randomBytes", v_randomBytes);
  zxv_export("Library", api);
}
