#include <zx.h>

int main(void) {
  Value ip = zx_import("ziran/ip/ip.c", "Ip");
  zxv_print(zx_method(ip, "address", "2001:0DB8:0:0::1"));
  Value net = zx_method(ip, "network", "192.0.2.129/25");
  if (zx_truth(zx_method(ip, "contains", net, "192.0.2.200"))) {
    zxv_print(net);
  }
  return 0;
}
