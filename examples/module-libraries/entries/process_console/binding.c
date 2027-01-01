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
  Value v_close = zx_import("ziran/process/console", "close");
  zx_set(api, "close", v_close);
  zxv_export("close", v_close);
  Value v_open = zx_import("ziran/process/console", "open");
  zx_set(api, "open", v_open);
  zxv_export("open", v_open);
  Value v_size = zx_import("ziran/process/console", "size");
  zx_set(api, "size", v_size);
  zxv_export("size", v_size);
  zxv_export("Library", api);
}
