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
  Value v_basename = zx_import("../../../../modules/process/path.ts", "basename");
  zx_set(api, "basename", v_basename);
  zxv_export("basename", v_basename, "any");
  Value v_dirname = zx_import("../../../../modules/process/path.ts", "dirname");
  zx_set(api, "dirname", v_dirname);
  zxv_export("dirname", v_dirname, "any");
  Value v_extname = zx_import("../../../../modules/process/path.ts", "extname");
  zx_set(api, "extname", v_extname);
  zxv_export("extname", v_extname, "any");
  Value v_join = zx_import("../../../../modules/process/path.ts", "join");
  zx_set(api, "join", v_join);
  zxv_export("join", v_join, "any");
  Value v_relative = zx_import("../../../../modules/process/path.ts", "relative");
  zx_set(api, "relative", v_relative);
  zxv_export("relative", v_relative, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; basename: any; dirname: any; "
             "extname: any; join: any; relative: any }");
}
