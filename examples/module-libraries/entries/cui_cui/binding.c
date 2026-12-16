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
  Value v_create = zx_import("../../../../modules/cui/cui.ts", "create");
  zx_set(api, "create", v_create);
  zxv_export("create", v_create, "any");
  Value v_slider = zx_import("../../../../modules/cui/cui.ts", "slider");
  zx_set(api, "slider", v_slider);
  zxv_export("slider", v_slider, "any");
  Value v_view = zx_import("../../../../modules/cui/cui.ts", "view");
  zx_set(api, "view", v_view);
  zxv_export("view", v_view, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; _cell(initial: any): any; create: "
             "any; slider: any; view: any }");
}
