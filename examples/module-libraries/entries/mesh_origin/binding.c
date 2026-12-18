#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_nodeOrigin = zx_import("../../../../modules/mesh/origin.ts", "nodeOrigin");
  zx_set(api, "nodeOrigin", v_nodeOrigin);
  zxv_export("nodeOrigin", v_nodeOrigin);
  zxv_export("Library", api);
}
