#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "start", zx_import("ziran/tcpip/tcpip", "start"));
  zxv_export("start", zx_get(api, "start"));
  zx_set(api, "udpBind", zx_import("ziran/tcpip/tcpip", "udpBind"));
  zxv_export("udpBind", zx_get(api, "udpBind"));
  zx_set(api, "udpSend", zx_import("ziran/tcpip/tcpip", "udpSend"));
  zxv_export("udpSend", zx_get(api, "udpSend"));
  zx_set(api, "poll", zx_import("ziran/tcpip/tcpip", "poll"));
  zxv_export("poll", zx_get(api, "poll"));
  zx_set(api, "receive", zx_import("ziran/tcpip/tcpip", "receive"));
  zxv_export("receive", zx_get(api, "receive"));
  zx_set(api, "closeEndpoint", zx_import("ziran/tcpip/tcpip", "closeEndpoint"));
  zxv_export("closeEndpoint", zx_get(api, "closeEndpoint"));
  zxv_export("Tcpip", api);
}
