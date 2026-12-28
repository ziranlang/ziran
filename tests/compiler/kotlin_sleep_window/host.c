/* A Linux boundary for Sleep's Android-only services. It logs every request, states the
 * few facts that are true of this host, and refuses the rest, so no device result is
 * ever invented. */
#include "services.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *reply(const char *body) {
  static const struct {
    const char *request, *reply;
  } facts[] = {
      {"\"op\":\"ready\"", "{\"ok\":true,\"sdkInt\":33}"},
      {"\"op\":\"packageName\"", "{\"ok\":true,\"packageName\":\"xyz.waozi.sleep\"}"},
      {"\"op\":\"checkSelfPermission\"", "{\"ok\":true,\"result\":-1}"},
      {"\"op\":\"currentIntent\"",
       "{\"ok\":true,\"intent\":{\"component\":{\"packageName\":\"xyz.waozi.sleep\","
       "\"className\":\"xyz.waozi.sleep.MainActivity\"},"
       "\"action\":\"android.intent.action.MAIN\"}}"},
      /* No other app sends intents to this window. */
      {"\"op\":\"newIntents\"", "{\"ok\":true,\"intents\":[]}"},
      /* This window has no system bars to style. */
      {"\"op\":\"darkSystemBars\"", "{\"ok\":true}"},
      /* Linux has no Android launcher shortcut manager. */
      {"\"op\":\"shortcutManager\"", "{\"ok\":true,\"value\":false}"},
      {"\"op\":\"getAppWidgetIds\"", "{\"ok\":true,\"value\":[]}"},
      {"\"op\":\"grants\"", "{\"ok\":true,\"value\":[]}"},
      {"\"op\":\"canScheduleExactAlarms\"", "{\"ok\":true,\"allowed\":false}"},
  };

  for (size_t i = 0; i < sizeof facts / sizeof *facts; i++) {
    if (strstr(body, facts[i].request)) {
      return facts[i].reply;
    }
  }
  return "{\"ok\":false,\"error\":\"UnsupportedOperationException\","
         "\"message\":\"unavailable on Linux\"}";
}

/* Android starts the application before its first activity asks for an intent. */
static void start_application(ZxRuntime *r) {
  static int started;
  if (started++) {
    return;
  }
  char *root =
      zx_to_utf8(r, r->program.strings[r->program.modules[r->program.root].id]);
  ZxValue name = zx_utf8(r, "xyz.waozi.sleep.SleepApp");
  zx_call(r, zx_export(r, root, "AndroidApplicationService"), &name, 1);
  free(root);
}

static ZxValue call(ZxRuntime *r, void *service, ZxValue request) {
  if (request.type != ZX_STRING) {
    fprintf(stderr, "HOST %s (value)\n", (char *)service);
    return zx_void();
  }
  char *body = zx_to_utf8(r, request);
  const char *answer = reply(body);
  fprintf(stderr, "HOST %s %.300s -> %.60s\n", (char *)service, body, answer);
  if (strstr(body, "\"op\":\"currentIntent\"")) {
    start_application(r);
  }
  free(body);
  return zx_utf8(r, answer);
}

void sleep_refuse(ZxRuntime *r, const char *service) {
  zx_register_service(r, service, call, (void *)service, NULL);
}
