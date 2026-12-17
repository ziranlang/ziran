#include <zx.h>

static void zx_module_init(void) {
  Value grid_rows = zx_import("../../../modules/ui/grid.ts", "gridRows");
  Value markdown = zx_import("../../../modules/ui/markdown.c", "MarkdownView");
  Value record = zx_get(zx_import("../../python-libs/values.c", "Values"), "record");
  zxv_export("gridRows", grid_rows, "(items: any, columns: number) => any");
  zxv_export("MarkdownView", markdown, "(props: any) => any");
  zxv_export("record", record, "(...pairs: any[]) => any");
  Value api = zx_props("gridRows", grid_rows, "MarkdownView", markdown);
  zxv_export(
      "Ui", api,
      "{ gridRows(items: any, columns: number): any; MarkdownView(props: any): any }");
}
