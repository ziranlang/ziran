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
  Value v_cancelAnimation = zx_import("ziran/react/reanimated", "cancelAnimation");
  zx_set(api, "cancelAnimation", v_cancelAnimation);
  zxv_export("cancelAnimation", v_cancelAnimation);
  Value v_makeMutable = zx_import("ziran/react/reanimated", "makeMutable");
  zx_set(api, "makeMutable", v_makeMutable);
  zxv_export("makeMutable", v_makeMutable);
  zxv_export("Library", api);
}
