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
  Value v_addDays = zx_import("ziran/time/civil", "addDays");
  zx_set(api, "addDays", v_addDays);
  zxv_export("addDays", v_addDays);
  Value v_addMonths = zx_import("ziran/time/civil", "addMonths");
  zx_set(api, "addMonths", v_addMonths);
  zxv_export("addMonths", v_addMonths);
  Value v_isoWeekDate = zx_import("ziran/time/civil", "isoWeekDate");
  zx_set(api, "isoWeekDate", v_isoWeekDate);
  zxv_export("isoWeekDate", v_isoWeekDate);
  Value v_occurrence = zx_import("ziran/time/civil", "occurrence");
  zx_set(api, "occurrence", v_occurrence);
  zxv_export("occurrence", v_occurrence);
  Value v_overlap = zx_import("ziran/time/civil", "overlap");
  zx_set(api, "overlap", v_overlap);
  zxv_export("overlap", v_overlap);
  zxv_export("Library", api);
}
