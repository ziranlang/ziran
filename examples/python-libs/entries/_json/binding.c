#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "encode_basestring",
         zx_import("ziran/python/json_strings", "encode_basestring"));
  zx_set(api, "encode_basestring_ascii",
         zx_import("ziran/python/json_strings", "encode_basestring_ascii"));
  zx_set(api, "scanstring", zx_import("ziran/python/json_strings", "scanstring"));
  zxv_export("Library", api);
}
