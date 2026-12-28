#include "services.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Exercise the actual ZX callbacks and capture the service boundary on Linux. */
static ZxValue stub(ZxRuntime *r, void *service, ZxValue request) {
  char *body = zx_to_utf8(r, request);
  printf("%s %s\n", (char *)service, body);
  const char *reply = "{\"ok\":true}";
  static int polls;
  if (strstr(body, "diary_backups") && strstr(body, "\"op\":\"all\"")) {
    reply = "{\"ok\":true,\"values\":{\"tree\":\"content://probe/tree/docs\"}}";
  } else if (strstr(body, "\"op\":\"grants\"")) {
    reply = "{\"ok\":true,\"value\":[]}";
  } else if (strstr(body, "\"op\":\"all\"")) {
    reply = "{\"ok\":true,\"values\":{\"since\":{\"type\":\"long\",\"value\":\"90\"}}}";
  } else if (strstr(body, "\"op\":\"ready\"")) {
    reply = "{\"ok\":true,\"sdkInt\":33}";
  } else if (strstr(body, "checkSelfPermission")) {
    reply = "{\"ok\":true,\"result\":0}";
  } else if (strstr(body, "\"op\":\"packageName\"")) {
    reply = "{\"ok\":true,\"packageName\":\"probe\"}";
  } else if (strstr(body, "\"op\":\"scheduler\"") ||
             strstr(body, "\"op\":\"hasEvents\"")) {
    reply = "{\"ok\":true,\"value\":true}";
  } else if (strstr(body, "\"op\":\"schedule\"")) {
    reply = "{\"ok\":true,\"value\":1}";
  } else if (strstr(body, "\"op\":\"pending\"")) {
    reply = "{\"ok\":true,\"token\":\"8\"}";
  } else if (strstr(body, "getAppWidgetIds")) {
    reply = "{\"ok\":true,\"value\":[12,13]}";
  } else if (strstr(body, "extractEvents")) {
    reply = "{\"ok\":true,\"value\":[{\"startTimeMillis\":\"100\",\"endTimeMillis\":"
            "\"320\",\"segmentDurationMillis\":\"220\",\"status\":0}]}";
  } else if (strstr(body, "requestSleepSegmentUpdates")) {
    reply = "{\"ok\":true,\"task\":\"1\"}";
  } else if (strstr(body, "removeSleepSegmentUpdates")) {
    reply = "{\"ok\":true,\"task\":\"2\"}";
  } else if (strstr(body, "\"task\":\"1\"")) {
    reply = polls++ ? "{\"ok\":true,\"done\":true}" : "{\"ok\":true,\"done\":false}";
  } else if (strstr(body, "\"task\":\"2\"")) {
    reply = "{\"ok\":false,\"error\":\"ExecutionException\",\"done\":true}";
  }
  free(body);
  return zx_utf8(r, reply);
}

static void dispatch(ZxRuntime *r, const char *name, const char *body,
                     const char *expected) {
  char *id = zx_to_utf8(r, r->program.strings[r->program.modules[r->program.root].id]);
  ZxValue callback = zx_export(r, id, name), message = zx_utf8(r, body);
  char *result = zx_to_utf8(r, zx_call(r, callback, &message, 1));
  assert(!strcmp(result, expected));
  free(result);
  free(id);
}

int main(int argc, char **argv) {
  assert(argc == 2 || argc == 3);
  FILE *file = fopen(argv[1], "rb");
  assert(file && !fseek(file, 0, SEEK_END));
  long length = ftell(file);
  rewind(file);
  unsigned char *image = malloc(length);
  assert(image && fread(image, 1, length, file) == (size_t)length);
  fclose(file);
  ZxRuntime runtime = {0}, *r = &runtime;
  zx_load(r, image, length);
  const char *services[] = {"private-storage",
                            "gatt",
                            "broadcasts",
                            "background-jobs",
                            "started-services",
                            "app-widgets",
                            "sleep-segments",
                            "content-access",
                            NULL};
  for (int i = 0; services[i]; ++i) {
    zx_register_service(r, services[i], stub, (void *)services[i], NULL);
  }
  zx_start(r);
  if (argc == 3) {
    dispatch(r, "AndroidApplicationService", "xyz.waozi.sleep.Probe", "ready");
    dispatch(r, "AndroidBroadcastService",
             "{\"component\":{\"className\":\"xyz.waozi.sleep.AutoSleepReceiver\"},"
             "\"action\":\"xyz.waozi.sleep.SEGMENTS\",\"extras\":{}}",
             "pending:1");
    dispatch(r, "AndroidBroadcastService",
             "{\"component\":{\"className\":\"xyz.waozi.sleep.SleepWidget\"},"
             "\"action\":\"android.appwidget.action.APPWIDGET_UPDATE\",\"extras\":{"
             "\"appWidgetIds\":{\"type\":\"intArray\",\"value\":[12]}}}",
             "pending:2");
    dispatch(r, "AndroidStartedService",
             "{\"component\":\"xyz.waozi.sleep.CloudBackupJob\",\"op\":\"create\"}",
             "ready");
    dispatch(r, "AndroidStartedService",
             "{\"component\":\"xyz.waozi.sleep.CloudBackupJob\",\"op\":\"startJob\","
             "\"job\":{\"token\":\"9\",\"jobId\":724631}}",
             "true");
  } else {
    const char *jobs = "AndroidStartedService";
    dispatch(r, jobs, "{\"component\":\"probe.Backup\",\"op\":\"create\"}", "ready");
    dispatch(r, jobs,
             "{\"component\":\"probe.Backup\",\"op\":\"startJob\",\"job\":{\"token\":"
             "\"7\",\"jobId\":42}}",
             "true");
    dispatch(r, jobs,
             "{\"component\":\"probe.Backup\",\"op\":\"stopJob\",\"job\":{\"token\":"
             "\"7\",\"jobId\":42}}",
             "true");
    dispatch(r, jobs, "{\"component\":\"probe.Backup\",\"op\":\"destroy\"}", "done");
    dispatch(
        r, "AndroidBroadcastService",
        "{\"component\":{\"className\":\"probe.Widget\"},\"action\":\"android."
        "appwidget.action.APPWIDGET_UPDATE\",\"extras\":{\"appWidgetIds\":{\"type\":"
        "\"intArray\",\"value\":[12]}}}",
        "done");
    dispatch(r, "AndroidBroadcastService",
             "{\"component\":{\"className\":\"probe.Events\"},\"extras\":{\"days\":{"
             "\"type\":\"intList\",\"value\":[3]}}}",
             "done");
  }
  while (zx_async_pending(r)) {
    if (!zx_async_pump(r)) {
      nanosleep(&(struct timespec){0, 1000000}, NULL);
    }
  }
  if (argc == 3) {
    dispatch(r, "AndroidBroadcastResultService", "check:1", "done");
    dispatch(r, "AndroidBroadcastResultService", "check:2", "done");
  }
  zx_dispose(r);
  free(image);
}
