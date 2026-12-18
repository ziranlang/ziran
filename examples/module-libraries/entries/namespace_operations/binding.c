#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_startFileJob =
      zx_import("../../../../modules/namespace/operations.ts", "startFileJob");
  zx_set(api, "startFileJob", v_startFileJob);
  zxv_export("startFileJob", v_startFileJob);
  Value v_stepFileJob =
      zx_import("../../../../modules/namespace/operations.ts", "stepFileJob");
  zx_set(api, "stepFileJob", v_stepFileJob);
  zxv_export("stepFileJob", v_stepFileJob);
  zxv_export("Library", api);
}
