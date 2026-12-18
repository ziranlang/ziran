#include <zx.h>

int main(void) {
  Value ordinal = zx_import("ziran/time/calendar.ts", "dayOrdinal");
  Value calendar = zx_import("ziran/time/calendar.ts", "calendarDate");
  double day = zx_number(zx_call(ordinal, 20240228));
  zxv_print(zx_call(calendar, day + 1));
  zxv_print(zx_call(calendar, day + 2));
  return 0;
}
