#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "bisect_left",
         zx_import("../../../../modules/python-collections/bisect.c", "bisect_left"));
  zx_set(api, "bisect_right",
         zx_import("../../../../modules/python-collections/bisect.c", "bisect_right"));
  zxv_export("Library", api, "{ bisect_left: any; bisect_right: any }");
}
