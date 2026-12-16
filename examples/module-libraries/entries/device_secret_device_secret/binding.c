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
  Value v_request =
      zx_import("../../../../modules/device-secret/device-secret.ts", "request");
  zx_set(api, "request", v_request);
  zxv_export("request", v_request, "any");
  zxv_export("Library", api, "{ _isUndefined(value: any): boolean; request: any }");
}
