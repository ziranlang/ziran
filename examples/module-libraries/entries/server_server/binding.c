#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"), "(value: any) => boolean");
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"),
             "(...pairs: any[]) => any");
  Value v_accept = zx_import("../../../../modules/server/server.ts", "accept");
  zx_set(api, "accept", v_accept);
  zxv_export("accept", v_accept, "any");
  Value v_close = zx_import("../../../../modules/server/server.ts", "close");
  zx_set(api, "close", v_close);
  zxv_export("close", v_close, "any");
  Value v_closeClient =
      zx_import("../../../../modules/server/server.ts", "closeClient");
  zx_set(api, "closeClient", v_closeClient);
  zxv_export("closeClient", v_closeClient, "any");
  Value v_listen = zx_import("../../../../modules/server/server.ts", "listen");
  zx_set(api, "listen", v_listen);
  zxv_export("listen", v_listen, "any");
  Value v_poll = zx_import("../../../../modules/server/server.ts", "poll");
  zx_set(api, "poll", v_poll);
  zxv_export("poll", v_poll, "any");
  Value v_respond = zx_import("../../../../modules/server/server.ts", "respond");
  zx_set(api, "respond", v_respond);
  zxv_export("respond", v_respond, "any");
  Value v_send = zx_import("../../../../modules/server/server.ts", "send");
  zx_set(api, "send", v_send);
  zxv_export("send", v_send, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; accept: any; close: any; "
             "closeClient: any; listen: any; poll: any; respond: any; send: any }");
}
