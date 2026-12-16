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
  Value v_create = zx_import("../../../../modules/terminal/xterm.c", "create");
  zx_set(api, "create", v_create);
  zxv_export("create", v_create, "any");
  Value v_unicode15 = zx_import("../../../../modules/terminal/xterm.c", "unicode15");
  zx_set(api, "unicode15", v_unicode15);
  zxv_export("unicode15", v_unicode15, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; create: any; unicode15: any }");
}
