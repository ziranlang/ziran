#include "../host/android.h"

static ZxValue call(ZxRuntime *r, void *state, ZxValue request) {
  ZxValue reply = zx_java_call(r, state, request);
  return reply.type == ZX_VOID
             ? zx_utf8(r, "{\"state\":\"error\",\"error\":\"unavailable\"}")
             : reply;
}

void zx_theme_prepare(ZxRuntime *r, void *platform) {
  zx_register_service(r, "theme", call,
                      zx_java_service(platform, "com/ziran/modules/SystemTheme"),
                      zx_java_dispose);
}
