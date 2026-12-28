#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "decode", zx_import("ziran/python-compression/lzma", "decode"));
  zx_set(api, "encode", zx_import("ziran/python-compression/lzma", "encode"));
  zxv_export("Library", api);
}
