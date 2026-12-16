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
  Value v_bufferedProgressValue =
      zx_import("../../../../modules/mui/progress.ts", "bufferedProgressValue");
  zx_set(api, "bufferedProgressValue", v_bufferedProgressValue);
  zxv_export("bufferedProgressValue", v_bufferedProgressValue, "any");
  Value v_progressValue =
      zx_import("../../../../modules/mui/progress.ts", "progressValue");
  zx_set(api, "progressValue", v_progressValue);
  zxv_export("progressValue", v_progressValue, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; bufferedProgressValue: any; "
             "progressValue: any }");
}
