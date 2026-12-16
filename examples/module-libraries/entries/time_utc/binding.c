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
  Value v_formatUtc = zx_import("../../../../modules/time/utc.ts", "formatUtc");
  zx_set(api, "formatUtc", v_formatUtc);
  zxv_export("formatUtc", v_formatUtc, "any");
  Value v_parseUtc = zx_import("../../../../modules/time/utc.ts", "parseUtc");
  zx_set(api, "parseUtc", v_parseUtc);
  zxv_export("parseUtc", v_parseUtc, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; formatUtc: any; parseUtc: any }");
}
