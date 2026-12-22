#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "unhexlify", zx_import("ziran/python-binascii/binascii", "unhexlify"));
  zxv_export("Library", api);
}
