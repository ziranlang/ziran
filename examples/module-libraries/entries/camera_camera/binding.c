#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_close = zx_import("../../../../modules/camera/camera.ts", "close");
  zx_set(api, "close", v_close);
  zxv_export("close", v_close);
  Value v_poll = zx_import("../../../../modules/camera/camera.ts", "poll");
  zx_set(api, "poll", v_poll);
  zxv_export("poll", v_poll);
  zxv_export("Library", api);
}
