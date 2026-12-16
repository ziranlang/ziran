#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "calcsize",
         zx_import("../../../../modules/python-struct/struct.c", "calcsize"));
  zx_set(api, "pack", zx_import("../../../../modules/python-struct/struct.c", "pack"));
  zx_set(api, "unpack",
         zx_import("../../../../modules/python-struct/struct.c", "unpack"));
  zxv_export("Library", api, "{ calcsize: any; pack: any; unpack: any }");
}
