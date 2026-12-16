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
  Value v_appendSample =
      zx_import("../../../../modules/statistics/samples.ts", "appendSample");
  zx_set(api, "appendSample", v_appendSample);
  zxv_export("appendSample", v_appendSample, "any");
  Value v_average100 =
      zx_import("../../../../modules/statistics/samples.ts", "average100");
  zx_set(api, "average100", v_average100);
  zxv_export("average100", v_average100, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; appendSample: any; average100: any }");
}
