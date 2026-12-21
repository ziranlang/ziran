#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "../../modules/javascript/date_policy.h"

typedef struct {
  int calls;
} Zone;

/* An explicit 2024 New York transition table: the module gets only offsets,
 * never a host Date parser or constructor. */
static double zone_offset(void *context, double utc) {
  Zone *zone = context;
  zone->calls++;
  return utc >= 1710054000 && utc < 1730613600 ? -14400 : -18000;
}

int main(void) {
  Zone zone = {0};
  double gap[] = {2024, 2, 10, 2, 30, 0, 123};
  double fold[] = {2024, 10, 3, 1, 30, 0, 456};
  assert(js_date_make(gap, zone_offset, &zone) == 1710055800123.0);
  assert(js_date_make(fold, zone_offset, &zone) == 1730611800456.0);
  assert(zone.calls > 0);
  const char local_gap[] = "2024-03-10T02:30:00.123";
  assert(js_date_parse_iso(local_gap, sizeof local_gap - 1, zone_offset, &zone) ==
         1710055800123.0);
  const char local_fold[] = "2024-11-03T01:30:00.456";
  assert(js_date_parse_iso(local_fold, sizeof local_fold - 1, zone_offset, &zone) ==
         1730611800456.0);
  const char date_only[] = "2024-03-10";
  assert(js_date_parse_iso(date_only, sizeof date_only - 1, zone_offset, &zone) ==
         1710028800000.0);
  const char explicit_utc[] = "2024-03-10T02:30:00.123Z";
  int calls = zone.calls;
  assert(js_date_parse_iso(explicit_utc, sizeof explicit_utc - 1, zone_offset, &zone) ==
         1710037800123.0);
  assert(zone.calls == calls);

  const char nul[] = "2000-01-01T00:00:00Z\0tail";
  assert(isnan(js_date_parse_iso(nul, sizeof nul - 1, NULL, NULL)));
  assert(isnan(js_date_parse_iso(NULL, 0, NULL, NULL)));
  const char complete[] = "+010000-12-31T23:59:59.123-05:30";
  for (size_t length = 1; length < sizeof complete; length++) {
    char *text = malloc(length);
    assert(text);
    memcpy(text, complete, length);
    (void)js_date_parse_iso(text, length, zone_offset, &zone);
    free(text);
  }

  double fields[7];
  assert(js_date_fields(-1, 0, fields));
  const double expected[] = {1969, 11, 31, 23, 59, 59, 999};
  for (int i = 0; i < 7; i++) {
    assert(fields[i] == expected[i]);
  }
  assert(!js_date_fields(NAN, 0, fields));
  char iso[27];
  assert(js_date_iso(-8640000000000000.0, iso) == 27);
  assert(!memcmp(iso, "-271821-04-20T00:00:00.000Z", 27));
  assert(js_date_iso(8640000000000000.0, iso) == 27);
  assert(!memcmp(iso, "+275760-09-13T00:00:00.000Z", 27));
  assert(js_date_iso(0, iso) == 24);
  assert(!memcmp(iso, "1970-01-01T00:00:00.000Z", 24));
  assert(!js_date_iso(0.1, iso));
  assert(!js_date_iso(INFINITY, iso));
  assert(!signbit(js_date_clip(-0.5)));
  return 0;
}
