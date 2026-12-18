#include <zx.h>

static void zx_module_init(void) {
  Value parse = zx_import("ziran/text/markdown_format.c", "parseDocument");
  Value render = zx_import("ziran/text/markdown_format.c", "renderHtml");
  zxv_export("parseDocument", parse);
  zxv_export("renderHtml", render);
  Value api = zx_props("parseDocument", parse, "renderHtml", render);
  zxv_export("Text", api);
}
