#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "bytearray",
         zx_import("../../../../modules/python/buffers.c", "bytearray"));
  zx_set(api, "memoryview",
         zx_import("../../../../modules/python/buffers.c", "memoryview"));
  zxv_export("Library", api, "{ bytearray: any; memoryview: any }");
}
