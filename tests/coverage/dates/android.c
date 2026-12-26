/* Exercise the shared Gregorian core across its four-digit civil range. */
#include "../../../modules/time/gregorian.h"
#include <stdio.h>

int main(void) {
  int ord = 0;
  for (int y = 1; y <= 9999; y++) {
    for (int m = 1; m <= 12; m++) {
      for (int d = 1; d <= ziran_days_in_month(y, m); d++) {
        int date = 10000 * y + 100 * m + d;
        int days = ++ord - 719163;
        if (ziran_calendar_date(days) != date || ziran_day_ordinal(date) != days ||
            ziran_weekday_of(y, m, d) != (ord - 1) % 7 ||
            ziran_days_from_civil(y, m, d) != days ||
            ziran_ymd_to_ord(y, m, d) != ord) {
          fprintf(stderr, "Failed date %08d\n", date);
          return 1;
        }
      }
    }
  }
  printf("%d dates passed\n", ord);
  return ord != 3652059;
}
