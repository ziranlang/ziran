#include <zx.h>

static void zx_module_init(void) {
  Value encode = zx_import("ziran/qr/encode.ts", "encode");
  zxv_export("encode", encode);
  Value api = zx_props("encode", encode);
  zxv_export("Qr", api);
}
