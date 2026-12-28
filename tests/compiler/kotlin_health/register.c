#include "services.h"
#include <stdlib.h>
#include <string.h>

static ZxValue health(ZxRuntime *r, void *state, ZxValue request) {
  static int cancelled, pending;
  static const char *result;
  (void)state;
  char *s = zx_to_utf8(r, request);
  const char *reply = "{\"id\":1}";
  if (strstr(s, "\"status\"")) {
    reply = "{\"value\":3}";
  } else if (strstr(s, "\"open\"")) {
    reply = "{\"value\":true}";
  } else if (strstr(s, "\"cancel\"")) {
    cancelled = 1;
    reply = "{}";
  } else if (strstr(s, "\"poll\"")) {
    if (!result) {
      abort();
    }
    reply = pending-- ? "{\"pending\":true}" : result;
  } else {
    pending = 1;
    if (strstr(s, "\"wait\"")) {
      result = NULL;
    } else if (strstr(s, "getGrantedPermissions") && cancelled) {
      result = "{\"value\":[\"android.permission.health.READ_SLEEP\"]}";
    } else if (strstr(s, "readRecords") && strstr(s, "\"start\":8000000") &&
               strstr(s, "\"end\":2600000000")) {
      result = "{\"value\":{\"records\":[{\"startTime\":900000000,\"endTime\":"
               "910000000}],\"pageToken\":null}}";
    } else if (strstr(s, "insertRecords") && strstr(s, "sleep-2000000000") &&
               strstr(s, "\"endTime\":2100000000")) {
      result = "{\"value\":{\"recordIdsList\":[\"exported\"]}}";
    } else if (strstr(s, "readRecords") && strstr(s, "\"start\":1000") &&
               strstr(s, "\"end\":9000")) {
      if (strstr(s, "HeartRateRecord")) {
        result =
            "{\"value\":{\"records\":[{\"startTime\":1000,\"endTime\":9000,\"samples\":"
            "[{\"time\":3000,\"beatsPerMinute\":63}]}],\"pageToken\":null}}";
      } else if (strstr(s, "\"pageToken\":\"second\"")) {
        result = "{\"value\":{\"records\":[{\"startTime\":4000,\"endTime\":9000,"
                 "\"metadata\":{\"dataOrigin\":{\"packageName\":\"phone\"}},\"stages\":"
                 "[]}],\"pageToken\":null}}";
      } else if (strstr(s, "SleepSessionRecord")) {
        result = "{\"value\":{\"records\":[{\"startTime\":1000,\"endTime\":4000,"
                 "\"metadata\":{\"dataOrigin\":{\"packageName\":\"watch\"}},\"stages\":"
                 "[{\"startTime\":2000,\"endTime\":3000,\"stage\":5}]}],\"pageToken\":"
                 "\"second\"}}";
      } else {
        abort();
      }
    } else if (strstr(s, "insertRecords") && strstr(s, "sleep-1000") &&
               strstr(s, "startZoneOffset")) {
      result = "{\"value\":{\"recordIdsList\":[\"inserted\"]}}";
    } else if (strstr(s, "getChangesToken")) {
      result = "{\"value\":\"cursor\"}";
    } else if (strstr(s, "getChanges") && strstr(s, "cursor")) {
      result = "{\"value\":{\"changes\":[],\"nextChangesToken\":\"next\"}}";
    } else if (strstr(s, "deleteRecords") && strstr(s, "timeRangeFilter")) {
      result = "{\"error\":\"SecurityException\"}";
    } else {
      abort();
    }
  }
  free(s);
  return zx_utf8(r, reply);
}

void zx_native_bind(ZxRuntime *r) {
  zx_register_service(r, "health-connect", health, NULL, NULL);
}
