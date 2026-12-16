#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "decode",
         zx_import("../../../../modules/python-codecs/codecs.c", "decode"));
  zx_set(api, "encode",
         zx_import("../../../../modules/python-codecs/codecs.c", "encode"));
  zxv_export("Library", api, "{ decode: any; encode: any }");
}
