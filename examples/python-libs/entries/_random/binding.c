#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "Random",
         zx_import("../../../../modules/python-random/random.c", "Random"));
  zxv_export("Library", api, "{ Random: any }");
}
