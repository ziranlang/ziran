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
  zx_set(api, "_cell", zx_import("../../state.c", "cell"));
  zxv_export("_cell", zx_get(api, "_cell"), "(initial: any) => any");
  Value v_browser = zx_import("../../../../modules/react/dom.c", "browser");
  zx_set(api, "browser", v_browser);
  zxv_export("browser", v_browser, "any");
  Value v_flushSync = zx_import("../../../../modules/react/dom.c", "flushSync");
  zx_set(api, "flushSync", v_flushSync);
  zxv_export("flushSync", v_flushSync, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; _cell(initial: any): any; browser: "
             "any; flushSync: any }");
}
