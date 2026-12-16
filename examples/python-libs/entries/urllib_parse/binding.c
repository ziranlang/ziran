#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "quote",
         zx_import("../../../../modules/python-urllib/urllib_parse.c", "quote"));
  zxv_export("Library", api, "{ quote: any }");
}
