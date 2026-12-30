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
  Value v_gdk_window_constrain_size =
      zx_import("ziran/gtk3/gdk", "gdk_window_constrain_size");
  zx_set(api, "gdk_window_constrain_size", v_gdk_window_constrain_size);
  zxv_export("gdk_window_constrain_size", v_gdk_window_constrain_size);
  zxv_export("Library", api);
}
