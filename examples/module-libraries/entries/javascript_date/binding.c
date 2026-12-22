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
  Value v_clipDateTime =
      zx_import("../../../../modules/javascript/date.c", "clipDateTime");
  zx_set(api, "clipDateTime", v_clipDateTime);
  zxv_export("clipDateTime", v_clipDateTime);
  Value v_formatISODate =
      zx_import("../../../../modules/javascript/date.c", "formatISODate");
  zx_set(api, "formatISODate", v_formatISODate);
  zxv_export("formatISODate", v_formatISODate);
  Value v_makeUTCDate =
      zx_import("../../../../modules/javascript/date.c", "makeUTCDate");
  zx_set(api, "makeUTCDate", v_makeUTCDate);
  zxv_export("makeUTCDate", v_makeUTCDate);
  Value v_parseISODateUTC =
      zx_import("../../../../modules/javascript/date.c", "parseISODateUTC");
  zx_set(api, "parseISODateUTC", v_parseISODateUTC);
  zxv_export("parseISODateUTC", v_parseISODateUTC);
  zxv_export("Library", api);
}
