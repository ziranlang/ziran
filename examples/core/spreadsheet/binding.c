#include <zx.h>

static void zx_module_init(void) {
  Value create = zx_import("ziran/spreadsheet/workbook.c", "createWorkbook");
  zxv_export("createWorkbook", create);
  zxv_export("Workbook", zx_props("createWorkbook", create));
}
