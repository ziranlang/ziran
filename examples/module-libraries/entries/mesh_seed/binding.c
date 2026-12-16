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
  Value v_deriveAppKey = zx_import("../../../../modules/mesh/seed.ts", "deriveAppKey");
  zx_set(api, "deriveAppKey", v_deriveAppKey);
  zxv_export("deriveAppKey", v_deriveAppKey, "any");
  Value v_deriveDeviceSeed =
      zx_import("../../../../modules/mesh/seed.ts", "deriveDeviceSeed");
  zx_set(api, "deriveDeviceSeed", v_deriveDeviceSeed);
  zxv_export("deriveDeviceSeed", v_deriveDeviceSeed, "any");
  Value v_deriveEntityMasterKey =
      zx_import("../../../../modules/mesh/seed.ts", "deriveEntityMasterKey");
  zx_set(api, "deriveEntityMasterKey", v_deriveEntityMasterKey);
  zxv_export("deriveEntityMasterKey", v_deriveEntityMasterKey, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; deriveAppKey: any; "
             "deriveDeviceSeed: any; deriveEntityMasterKey: any }");
}
