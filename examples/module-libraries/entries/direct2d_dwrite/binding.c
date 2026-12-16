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
  Value v_DWriteIncrementalTabStop =
      zx_import("../../../../modules/direct2d/dwrite.c", "DWriteIncrementalTabStop");
  zx_set(api, "DWriteIncrementalTabStop", v_DWriteIncrementalTabStop);
  zxv_export("DWriteIncrementalTabStop", v_DWriteIncrementalTabStop, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; DWriteIncrementalTabStop: any }");
}
