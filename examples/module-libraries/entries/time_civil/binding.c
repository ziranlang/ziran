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
  Value v_buddhistDate = zx_import("ziran/time/civil", "buddhistDate");
  zx_set(api, "buddhistDate", v_buddhistDate);
  zxv_export("buddhistDate", v_buddhistDate);
  Value v_dayOfYear = zx_import("ziran/time/civil", "dayOfYear");
  zx_set(api, "dayOfYear", v_dayOfYear);
  zxv_export("dayOfYear", v_dayOfYear);
  Value v_isoWeekDate = zx_import("ziran/time/civil", "isoWeekDate");
  zx_set(api, "isoWeekDate", v_isoWeekDate);
  zxv_export("isoWeekDate", v_isoWeekDate);
  Value v_julianDate = zx_import("ziran/time/civil", "julianDate");
  zx_set(api, "julianDate", v_julianDate);
  zxv_export("julianDate", v_julianDate);
  Value v_julianDayNumber = zx_import("ziran/time/civil", "julianDayNumber");
  zx_set(api, "julianDayNumber", v_julianDayNumber);
  zxv_export("julianDayNumber", v_julianDayNumber);
  Value v_occurrence = zx_import("ziran/time/civil", "occurrence");
  zx_set(api, "occurrence", v_occurrence);
  zxv_export("occurrence", v_occurrence);
  Value v_overlap = zx_import("ziran/time/civil", "overlap");
  zx_set(api, "overlap", v_overlap);
  zxv_export("overlap", v_overlap);
  zxv_export("Library", api);
}
