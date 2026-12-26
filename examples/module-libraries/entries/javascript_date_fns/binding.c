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
  Value v_addMonths = zx_import("ziran/javascript/date-fns", "addMonths");
  zx_set(api, "addMonths", v_addMonths);
  zxv_export("addMonths", v_addMonths);
  Value v_format = zx_import("ziran/javascript/date-fns", "format");
  zx_set(api, "format", v_format);
  zxv_export("format", v_format);
  Value v_parseISO = zx_import("ziran/javascript/date-fns", "parseISO");
  zx_set(api, "parseISO", v_parseISO);
  zxv_export("parseISO", v_parseISO);
  zxv_export("Library", api);
}
