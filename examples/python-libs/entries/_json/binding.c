#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "encode_basestring",
         zx_import("../../../../modules/python/json_strings.c", "encode_basestring"));
  zx_set(api, "encode_basestring_ascii",
         zx_import("../../../../modules/python/json_strings.c",
                   "encode_basestring_ascii"));
  zx_set(api, "scanstring",
         zx_import("../../../../modules/python/json_strings.c", "scanstring"));
  zxv_export(
      "Library", api,
      "{ encode_basestring: any; encode_basestring_ascii: any; scanstring: any }");
}
