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
  Value v_startFileJob =
      zx_import("../../../../modules/namespace/operations.ts", "startFileJob");
  zx_set(api, "startFileJob", v_startFileJob);
  zxv_export("startFileJob", v_startFileJob, "any");
  Value v_stepFileJob =
      zx_import("../../../../modules/namespace/operations.ts", "stepFileJob");
  zx_set(api, "stepFileJob", v_stepFileJob);
  zxv_export("stepFileJob", v_stepFileJob, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; startFileJob: any; stepFileJob: any }");
}
