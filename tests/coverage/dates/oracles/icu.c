#include <stdio.h>
#include <unicode/ucal.h>
#include <unicode/ulocdata.h>

static int date(UCalendar *cal, UDate instant, UErrorCode *err) {
  ucal_setMillis(cal, instant, err);
  int y = ucal_get(cal, UCAL_YEAR, err), m = ucal_get(cal, UCAL_MONTH, err),
      d = ucal_get(cal, UCAL_DATE, err);
  return y * 10000 + (m + 1) * 100 + d;
}

int main(void) {
  UErrorCode err = U_ZERO_ERROR;
  UVersionInfo version;
  ulocdata_getCLDRVersion(version, &err);
  printf("%s %d.%d\n", U_ICU_VERSION, version[0], version[1]);
  UChar utc[] = {'U', 'T', 'C', 0};
  UCalendar *julian = ucal_open(utc, -1, "en_US", UCAL_GREGORIAN, &err);
  UCalendar *thai = ucal_open(utc, -1, "th_TH@calendar=buddhist", UCAL_DEFAULT, &err);
  ucal_setGregorianChange(julian, 8640000000000000.0, &err);
  long long seconds;
  while (U_SUCCESS(err) && scanf("%lld", &seconds) == 1) {
    int j = date(julian, seconds * 1000.0, &err),
        b = date(thai, seconds * 1000.0, &err);
    printf("%d %d %d\n", j, b, ucal_get(julian, UCAL_JULIAN_DAY, &err));
  }
  ucal_close(julian);
  ucal_close(thai);
  return U_FAILURE(err);
}
