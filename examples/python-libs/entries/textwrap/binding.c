#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "fill",
         zx_import("../../../../modules/python-string/textwrap.c", "fill"));
  zxv_export("Library", api, "{ fill: any }");
}
