#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_formatUtc = zx_import("ziran/time/utc", "formatUtc");
  zx_set(api, "formatUtc", v_formatUtc);
  zxv_export("formatUtc", v_formatUtc);
  Value v_parseIsoDate = zx_import("ziran/time/utc", "parseIsoDate");
  zx_set(api, "parseIsoDate", v_parseIsoDate);
  zxv_export("parseIsoDate", v_parseIsoDate);
  Value v_parseUtc = zx_import("ziran/time/utc", "parseUtc");
  zx_set(api, "parseUtc", v_parseUtc);
  zxv_export("parseUtc", v_parseUtc);
  zxv_export("Library", api);
}
