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
  Value v_createTheme = zx_import("../../../../modules/mui/theme.ts", "createTheme");
  zx_set(api, "createTheme", v_createTheme);
  zxv_export("createTheme", v_createTheme, "any");
  Value v_spacing = zx_import("../../../../modules/mui/theme.ts", "spacing");
  zx_set(api, "spacing", v_spacing);
  zxv_export("spacing", v_spacing, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; createTheme: any; spacing: any }");
}
