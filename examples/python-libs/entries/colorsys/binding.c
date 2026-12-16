#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "hsv_to_rgb",
         zx_import("../../../../modules/python-colorsys/colorsys.c", "hsv_to_rgb"));
  zxv_export("Library", api, "{ hsv_to_rgb: any }");
}
