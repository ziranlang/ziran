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
  Value v_calendarDate =
      zx_import("../../../../modules/time/calendar.ts", "calendarDate");
  zx_set(api, "calendarDate", v_calendarDate);
  zxv_export("calendarDate", v_calendarDate, "any");
  Value v_dayOrdinal = zx_import("../../../../modules/time/calendar.ts", "dayOrdinal");
  zx_set(api, "dayOrdinal", v_dayOrdinal);
  zxv_export("dayOrdinal", v_dayOrdinal, "any");
  Value v_lastDayOfMonth =
      zx_import("../../../../modules/time/calendar.ts", "lastDayOfMonth");
  zx_set(api, "lastDayOfMonth", v_lastDayOfMonth);
  zxv_export("lastDayOfMonth", v_lastDayOfMonth, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; calendarDate: any; dayOrdinal: any; "
             "lastDayOfMonth: any }");
}
