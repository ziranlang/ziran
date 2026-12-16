#include <zx.h>

static void zx_module_init(void) {
  Value image = zx_import("../../../../modules/pillow/pil.c", "Image");
  Value api = zx_props("create", zx_get(image, "new"));
  zxv_export("Library", zx_props("Image", api),
             "{ Image: { create(...args: any[]): any } }");
}
