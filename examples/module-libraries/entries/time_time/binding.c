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
  Value v_clockMinute = zx_import("../../../../modules/time/time.ts", "clockMinute");
  zx_set(api, "clockMinute", v_clockMinute);
  zxv_export("clockMinute", v_clockMinute, "any");
  Value v_clockText = zx_import("../../../../modules/time/time.ts", "clockText");
  zx_set(api, "clockText", v_clockText);
  zxv_export("clockText", v_clockText, "any");
  Value v_dateText = zx_import("../../../../modules/time/time.ts", "dateText");
  zx_set(api, "dateText", v_dateText);
  zxv_export("dateText", v_dateText, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; clockMinute: any; clockText: any; "
             "dateText: any }");
}
