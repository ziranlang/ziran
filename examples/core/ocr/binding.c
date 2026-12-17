#include <zx.h>

static void zx_module_init(void) {
  Value recognize = zx_import("../../../modules/ocr/ocr.ts", "recognize");
  zxv_export("recognize", recognize, "(handle: number) => any");
  Value api = zx_props("recognize", recognize);
  zxv_export("Ocr", api, "{ recognize(handle: number): any }");
}
