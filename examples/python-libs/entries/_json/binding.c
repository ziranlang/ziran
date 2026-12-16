#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "encode_basestring",
         zx_import("../../../../modules/python/json_strings.c", "encode_basestring"));
  zxv_export("Library", api, "{ encode_basestring: any }");
}
