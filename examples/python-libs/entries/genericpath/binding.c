#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "commonprefix",
         zx_import("../../../../modules/python-pathlib/genericpath.c", "commonprefix"));
  zxv_export("Library", api, "{ commonprefix: any }");
}
