#include <zx.h>

int main(void) {
  zx_call(zx_import("ziran/tcpip/tcpip", "start"), "10.0.0.1", "fd00::1");
  Value sock = zx_call(zx_import("ziran/tcpip/tcpip", "udpBind"), "fd00::1", 9000);
  zx_call(zx_import("ziran/tcpip/tcpip", "udpSend"), sock, "fd00::1", 9000, "00ff41");
  zx_call(zx_import("ziran/tcpip/tcpip", "poll"), 0);
  zxv_print(zx_call(zx_import("ziran/tcpip/tcpip", "receive"), sock));
  zx_call(zx_import("ziran/tcpip/tcpip", "closeEndpoint"), sock);
  return 0;
}
