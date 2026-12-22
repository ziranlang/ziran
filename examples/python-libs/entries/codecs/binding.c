#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "decode", zx_import("ziran/python-codecs/codecs", "decode"));
  zx_set(api, "encode", zx_import("ziran/python-codecs/codecs", "encode"));
  zxv_export("Library", api);
}
