#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "unhexlify",
         zx_import("../../../../modules/python-binascii/binascii.c", "unhexlify"));
  zxv_export("Library", api, "{ unhexlify: any }");
}
