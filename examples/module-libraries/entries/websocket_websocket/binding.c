#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value _fixture_websocket_inputs_ts_address =
      zx_import("../../websocket-inputs.ts", "address");
  zx_set(api, "_fixture_websocket_inputs_ts_address",
         _fixture_websocket_inputs_ts_address);
  zxv_export("_fixture_websocket_inputs_ts_address", _fixture_websocket_inputs_ts_address);
  Value _fixture_websocket_inputs_ts_nextEvent =
      zx_import("../../websocket-inputs.ts", "nextEvent");
  zx_set(api, "_fixture_websocket_inputs_ts_nextEvent",
         _fixture_websocket_inputs_ts_nextEvent);
  zxv_export("_fixture_websocket_inputs_ts_nextEvent", _fixture_websocket_inputs_ts_nextEvent);
  Value v_close = zx_import("../../../../modules/websocket/websocket.ts", "close");
  zx_set(api, "close", v_close);
  zxv_export("close", v_close);
  Value v_connect = zx_import("../../../../modules/websocket/websocket.ts", "connect");
  zx_set(api, "connect", v_connect);
  zxv_export("connect", v_connect);
  Value v_poll = zx_import("../../../../modules/websocket/websocket.ts", "poll");
  zx_set(api, "poll", v_poll);
  zxv_export("poll", v_poll);
  Value v_send = zx_import("../../../../modules/websocket/websocket.ts", "send");
  zx_set(api, "send", v_send);
  zxv_export("send", v_send);
  zxv_export("Library", api);
}
