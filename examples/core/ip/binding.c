#include <zx.h>

static void zx_module_init(void) {
  Value ip = zx_import("ziran/ip/ip.c", "Ip");
  zxv_export("Ip", ip);
}
