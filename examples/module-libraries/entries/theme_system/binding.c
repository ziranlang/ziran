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
  Value v_parseSystemTheme =
      zx_import("../../../../modules/theme/system.ts", "parseSystemTheme");
  zx_set(api, "parseSystemTheme", v_parseSystemTheme);
  zxv_export("parseSystemTheme", v_parseSystemTheme, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; parseSystemTheme: any }");
}
