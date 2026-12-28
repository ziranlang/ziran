#include "services.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

void zx_activity_lifecycle_prepare(ZxRuntime *, void *);

static ZxValue camera(ZxRuntime *r, void *data, ZxValue request) {
  static int opened, closed, poll;
  (void)data;
  char *op = zx_to_utf8(r, request);
  const char *value = "true";
  if (!strcmp(op, "status")) {
    value = "0";
  } else if (!strcmp(op, "open")) {
    assert(!opened++);
    value = "42";
  } else if (!strcmp(op, "poll:42")) {
    assert(opened && !closed);
    value = poll == 0   ? "{\"kind\":4,\"count\":2,\"probability\":-1}"
            : poll == 1 ? "{\"kind\":4,\"count\":1,\"probability\":0.9}"
                        : "{}";
    ++poll;
  } else if (!strcmp(op, "unbind:42")) {
    assert(opened && !closed);
  } else if (!strcmp(op, "close:42")) {
    assert(opened && !closed++);
  } else {
    assert(!strcmp(op, "verify") && closed && poll >= 2);
  }
  free(op);
  return zx_utf8(r, value);
}

void zx_native_bind(ZxRuntime *r) {
  zx_activity_lifecycle_prepare(r, NULL);
  zx_register_service(r, "camera-preview", camera, NULL, NULL);
}
