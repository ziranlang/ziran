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
  Value v_closeEndpoint = zx_import("ziran/tcpip/tcpip", "closeEndpoint");
  zx_set(api, "closeEndpoint", v_closeEndpoint);
  zxv_export("closeEndpoint", v_closeEndpoint);
  Value v_inputPacket = zx_import("ziran/tcpip/tcpip", "inputPacket");
  zx_set(api, "inputPacket", v_inputPacket);
  zxv_export("inputPacket", v_inputPacket);
  Value v_outputPacket = zx_import("ziran/tcpip/tcpip", "outputPacket");
  zx_set(api, "outputPacket", v_outputPacket);
  zxv_export("outputPacket", v_outputPacket);
  Value v_poll = zx_import("ziran/tcpip/tcpip", "poll");
  zx_set(api, "poll", v_poll);
  zxv_export("poll", v_poll);
  Value v_receive = zx_import("ziran/tcpip/tcpip", "receive");
  zx_set(api, "receive", v_receive);
  zxv_export("receive", v_receive);
  Value v_start = zx_import("ziran/tcpip/tcpip", "start");
  zx_set(api, "start", v_start);
  zxv_export("start", v_start);
  Value v_tcpAccept = zx_import("ziran/tcpip/tcpip", "tcpAccept");
  zx_set(api, "tcpAccept", v_tcpAccept);
  zxv_export("tcpAccept", v_tcpAccept);
  Value v_tcpConnect = zx_import("ziran/tcpip/tcpip", "tcpConnect");
  zx_set(api, "tcpConnect", v_tcpConnect);
  zxv_export("tcpConnect", v_tcpConnect);
  Value v_tcpListen = zx_import("ziran/tcpip/tcpip", "tcpListen");
  zx_set(api, "tcpListen", v_tcpListen);
  zxv_export("tcpListen", v_tcpListen);
  Value v_tcpWrite = zx_import("ziran/tcpip/tcpip", "tcpWrite");
  zx_set(api, "tcpWrite", v_tcpWrite);
  zxv_export("tcpWrite", v_tcpWrite);
  Value v_udpBind = zx_import("ziran/tcpip/tcpip", "udpBind");
  zx_set(api, "udpBind", v_udpBind);
  zxv_export("udpBind", v_udpBind);
  Value v_udpSend = zx_import("ziran/tcpip/tcpip", "udpSend");
  zx_set(api, "udpSend", v_udpSend);
  zxv_export("udpSend", v_udpSend);
  zxv_export("Library", api);
}
