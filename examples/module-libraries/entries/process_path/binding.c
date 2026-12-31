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
  Value v_basename = zx_import("ziran/process/path", "basename");
  zx_set(api, "basename", v_basename);
  zxv_export("basename", v_basename);
  Value v_dirname = zx_import("ziran/process/path", "dirname");
  zx_set(api, "dirname", v_dirname);
  zxv_export("dirname", v_dirname);
  Value v_extname = zx_import("ziran/process/path", "extname");
  zx_set(api, "extname", v_extname);
  zxv_export("extname", v_extname);
  Value v_join = zx_import("ziran/process/path", "join");
  zx_set(api, "join", v_join);
  zxv_export("join", v_join);
  Value v_relative = zx_import("ziran/process/path", "relative");
  zx_set(api, "relative", v_relative);
  zxv_export("relative", v_relative);
  Value v_relativeLexical = zx_import("ziran/process/path", "relativeLexical");
  zx_set(api, "relativeLexical", v_relativeLexical);
  zxv_export("relativeLexical", v_relativeLexical);
  zxv_export("Library", api);
}
