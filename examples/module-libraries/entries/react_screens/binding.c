#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_enableScreens =
      zx_import("../../../../modules/react/screens.c", "enableScreens");
  zx_set(api, "enableScreens", v_enableScreens);
  zxv_export("enableScreens", v_enableScreens);
  Value v_screensEnabled =
      zx_import("../../../../modules/react/screens.c", "screensEnabled");
  zx_set(api, "screensEnabled", v_screensEnabled);
  zxv_export("screensEnabled", v_screensEnabled);
  zxv_export("Library", api);
}
