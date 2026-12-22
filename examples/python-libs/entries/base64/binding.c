#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "b64decode", zx_import("ziran/python-binascii/base64", "b64decode"));
  zx_set(api, "b64encode", zx_import("ziran/python-binascii/base64", "b64encode"));
  zxv_export("Library", api);
}
