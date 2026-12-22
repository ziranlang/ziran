#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "bytearray", zx_import("ziran/python/buffers", "bytearray"));
  zx_set(api, "memoryview", zx_import("ziran/python/buffers", "memoryview"));
  zxv_export("Library", api);
}
