#include <zx.h>

int main(void) {
  Value parse = zx_import("../../../modules/text/markdown_format.c", "parseDocument");
  Value render = zx_import("../../../modules/text/markdown_format.c", "renderHtml");
  Value doc = zx_call(parse, "# Notes\n\nHello **world**.");
  zxv_print(zx_get(zx_get(zx_get(doc, "children"), 0), "kind"));
  zxv_print(zx_method(zx_call(render, doc), "trim"));
  return 0;
}
