#include "protocol.h"
#include "../host/android.h"

static ZxValue call(ZxRuntime *r, void *state, ZxValue request) {
  ZxFilesRequest q = {0};
  int valid = zx_files_request(r, request, &q);
  zx_files_request_free(&q);
  if (!valid) {
    return zx_files_error(r, "request");
  }
  ZxValue reply = zx_java_call(r, state, request);
  return reply.type == ZX_VOID ? zx_files_error(r, "io") : reply;
}

void zx_files_prepare(ZxRuntime *r, void *platform) {
  zx_register_service(r, "files", call,
                      zx_java_service(platform, "com/ziran/modules/Files"),
                      zx_java_dispose);
}
