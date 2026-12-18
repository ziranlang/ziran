#include <zx.h>

static void zx_module_init(void) {
  Value grid_rows = zx_import("ziran/ui/grid.ts", "gridRows");
  Value markdown = zx_import("ziran/ui/markdown.c", "MarkdownView");
  Value record = zx_get(zx_import("../../python-libs/values.c", "Values"), "record");
  zxv_export("gridRows", grid_rows);
  zxv_export("MarkdownView", markdown);
  zxv_export("record", record);
  Value api = zx_props("gridRows", grid_rows, "MarkdownView", markdown);
  zxv_export(
      "Ui", api);
}
