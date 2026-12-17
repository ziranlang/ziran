#include <zx.h>

static void zx_module_init(void) {
  Value gzip = zx_import("../../../modules/zip/zlib.c", "gzipSync");
  Value gunzip = zx_import("../../../modules/zip/zlib.c", "gunzipSync");
  Value api = zx_props("gzipSync", gzip, "gunzipSync", gunzip);
  zxv_export("Zip", api,
             "{ gzipSync(bytes: any, options?: any): any; gunzipSync(bytes: any, "
             "options?: any): any }");
}
