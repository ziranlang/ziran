#include <zx.h>

static void zx_module_init(void) {
  Value parse = zx_import("../../../modules/text/markdown_format.c", "parseDocument");
  Value render = zx_import("../../../modules/text/markdown_format.c", "renderHtml");
  zxv_export("parseDocument", parse, "(source: string) => any");
  zxv_export("renderHtml", render, "(doc: any) => string");
  Value api = zx_props("parseDocument", parse, "renderHtml", render);
  zxv_export("Text", api,
             "{ parseDocument(source: string): any; renderHtml(doc: any): string }");
}
