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
  Value v_process = zx_import("../../../../modules/process/node.ts", "process");
  zx_set(api, "process", v_process);
  zxv_export("process", v_process, "any");
  zxv_export("Library", api, "{ _isUndefined(value: any): boolean; process: any }");
}
