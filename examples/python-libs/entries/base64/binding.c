#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "b64decode",
         zx_import("../../../../modules/python-binascii/base64.c", "b64decode"));
  zx_set(api, "b64encode",
         zx_import("../../../../modules/python-binascii/base64.c", "b64encode"));
  zxv_export("Library", api, "{ b64decode: any; b64encode: any }");
}
