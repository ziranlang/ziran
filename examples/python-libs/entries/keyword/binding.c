#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "iskeyword",
         zx_import("../../../../modules/python-keyword/keyword.c", "iskeyword"));
  zxv_export("Library", api, "{ iskeyword: any }");
}
