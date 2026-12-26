#include <zx.h>

static void zx_module_init(void) {
  Value transform = zx_import("ziran/text/standards.c", "transform");
  Value boundaries = zx_import("ziran/text/standards.c", "boundaries");
  Value order = zx_import("ziran/text/standards.c", "visualOrder");
  zxv_export("transform", transform);
  zxv_export("boundaries", boundaries);
  zxv_export("visualOrder", order);
  zxv_export("Unicode", zx_props("transform", transform, "boundaries", boundaries,
                                 "visualOrder", order));
}
