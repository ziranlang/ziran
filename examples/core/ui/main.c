#include <zx.h>

int main(void) {
  Value grid_rows = zx_import("../../../modules/ui/grid.ts", "gridRows");
  Value markdown = zx_import("../../../modules/ui/markdown.c", "MarkdownView");
  Value rows = zx_call(grid_rows, zx_list(1, 2, 3, 4, 5), 2);
  zxv_print(zx(zx_length(rows)));
  zxv_print(zx_get(zx_get(rows, 2), 0));
  Value doc = zx_call(markdown, zx_props("source", "# café 😀\n\n[Guide](./guide.md)"));
  Value children = zx_get(doc, "children");
  zxv_print(zx_get(zx_get(children, 0), "tag"));
  zxv_print(zx_get(zx_get(zx_get(zx_get(zx_get(children, 2), "children"), 0), "props"),
                   "href"));
  return 0;
}
