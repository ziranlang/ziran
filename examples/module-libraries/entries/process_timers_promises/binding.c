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
  zx_set(api, "_subscribe", zx_import("../../async-values.c", "subscribe"));
  zxv_export("_subscribe", zx_get(api, "_subscribe"),
             "(promise: any, completed: any) => any");
  Value v_setTimeout =
      zx_import("../../../../modules/process/timers-promises.c", "setTimeout");
  zx_set(api, "setTimeout", v_setTimeout);
  zxv_export("setTimeout", v_setTimeout, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; _subscribe(promise: any, completed: "
             "any): any; setTimeout: any }");
}
