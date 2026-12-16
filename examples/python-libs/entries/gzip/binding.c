#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "compress",
         zx_import("../../../../modules/python-compression/gzip.c", "compress"));
  zx_set(api, "decompress",
         zx_import("../../../../modules/python-compression/gzip.c", "decompress"));
  zxv_export("Library", api, "{ compress: any; decompress: any }");
}
