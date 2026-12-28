#include "services.h"
#include <stdlib.h>
#include <string.h>

void zx_private_storage_prepare(ZxRuntime *, void *);

/* Answer Sleep's dialogs as Android does: open, stay pending, then report the
 * choice. A time dialog that opens at midnight is left without one. */
static ZxValue dialogs(ZxRuntime *r, void *data, ZxValue request) {
  static int polls;
  (void)data;
  char *body = zx_to_utf8(r, request);
  const char *reply = "{\"ok\":false,\"error\":\"IllegalArgumentException\"}";
  if (!strcmp(body, "{\"op\":\"pickTime\",\"hour\":22,\"minute\":45,\"is24\":true}")) {
    reply = "{\"ok\":true,\"id\":1}";
  } else if (!strcmp(body,
                     "{\"op\":\"pickDate\",\"year\":2026,\"month\":11,\"day\":27}")) {
    reply = "{\"ok\":true,\"id\":2}";
  } else if (!strcmp(body,
                     "{\"op\":\"pickTime\",\"hour\":0,\"minute\":0,\"is24\":false}")) {
    reply = "{\"ok\":true,\"id\":3}";
  } else if (strstr(body, "\"poll\"") && polls++ < 3) {
    reply = "{\"ok\":true,\"pending\":true}";
  } else if (!strcmp(body, "{\"op\":\"poll\",\"id\":1}")) {
    reply = "{\"ok\":true,\"values\":[6,30]}";
  } else if (!strcmp(body, "{\"op\":\"poll\",\"id\":2}")) {
    reply = "{\"ok\":true,\"values\":[2027,0,2]}";
  } else if (!strcmp(body, "{\"op\":\"poll\",\"id\":3}")) {
    reply = "{\"ok\":true,\"values\":null}";
  }
  free(body);
  return zx_utf8(r, reply);
}

void zx_native_bind(ZxRuntime *runtime) {
  zx_private_storage_prepare(runtime, NULL);
  zx_register_service(runtime, "activity-results", dialogs, NULL, NULL);
}
