#include "protocol.h"
#include "../host/android.h"

static ZxValue call(ZxRuntime *r, void *state, ZxValue request) {
  ZxHttpRequest q = {0};
  int valid = zx_http_request(r, request, &q);
  zx_http_request_free(&q);
  if (!valid) {
    return zx_http_error(r, "request");
  }
  ZxValue reply = zx_java_call(r, state, request);
  return reply.type == ZX_VOID ? zx_http_error(r, "network") : reply;
}

void zx_http_prepare(ZxRuntime *r, void *platform) {
  zx_register_service(r, "http", call,
                      zx_java_service(platform, "com/ziran/modules/Http"),
                      zx_java_dispose);
}
