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
  Value v_list = zx_import("../../../../modules/tasks/tasks.ts", "list");
  zx_set(api, "list", v_list);
  zxv_export("list", v_list, "any");
  Value v_wait = zx_import("../../../../modules/tasks/tasks.ts", "wait");
  zx_set(api, "wait", v_wait);
  zxv_export("wait", v_wait, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; list: any; wait: any }");
}
