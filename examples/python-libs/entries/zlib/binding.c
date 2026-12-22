#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "compress", zx_import("ziran/python-compression/zlib", "compress"));
  zx_set(api, "decompress", zx_import("ziran/python-compression/zlib", "decompress"));
  zxv_export("Library", api);
}
