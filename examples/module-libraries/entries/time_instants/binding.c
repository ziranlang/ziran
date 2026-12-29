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
  Value v_civilDays = zx_import("ziran/time/instants", "civilDays");
  zx_set(api, "civilDays", v_civilDays);
  zxv_export("civilDays", v_civilDays);
  Value v_civilFields = zx_import("ziran/time/instants", "civilFields");
  zx_set(api, "civilFields", v_civilFields);
  zxv_export("civilFields", v_civilFields);
  zxv_export("Library", api);
}
