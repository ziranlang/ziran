#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value _fixture_callbacks_c_attempt = zx_import("../../callbacks.c", "attempt");
  zx_set(api, "_fixture_callbacks_c_attempt", _fixture_callbacks_c_attempt);
  zxv_export("_fixture_callbacks_c_attempt", _fixture_callbacks_c_attempt);
  Value v_datagram = zx_import("ziran/ip/socks5", "datagram");
  zx_set(api, "datagram", v_datagram);
  zxv_export("datagram", v_datagram);
  Value v_greeting = zx_import("ziran/ip/socks5", "greeting");
  zx_set(api, "greeting", v_greeting);
  zxv_export("greeting", v_greeting);
  Value v_login = zx_import("ziran/ip/socks5", "login");
  zx_set(api, "login", v_login);
  zxv_export("login", v_login);
  Value v_message = zx_import("ziran/ip/socks5", "message");
  zx_set(api, "message", v_message);
  zxv_export("message", v_message);
  Value v_readDatagram = zx_import("ziran/ip/socks5", "readDatagram");
  zx_set(api, "readDatagram", v_readDatagram);
  zxv_export("readDatagram", v_readDatagram);
  Value v_readGreeting = zx_import("ziran/ip/socks5", "readGreeting");
  zx_set(api, "readGreeting", v_readGreeting);
  zxv_export("readGreeting", v_readGreeting);
  Value v_readMessage = zx_import("ziran/ip/socks5", "readMessage");
  zx_set(api, "readMessage", v_readMessage);
  zxv_export("readMessage", v_readMessage);
  zxv_export("Library", api);
}
