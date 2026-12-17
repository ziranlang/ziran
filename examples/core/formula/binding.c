#include <zx.h>

static void zx_module_init(void) {
  Value relocate = zx_import("../../../modules/formula/reference.c", "relocate");
  Value shift = zx_import("../../../modules/formula/reference.c", "shiftReferences");
  Value record = zx_get(zx_import("../../python-libs/values.c", "Values"), "record");
  zxv_export("relocate", relocate,
             "(formula: string, rows: number, cols: number) => string");
  zxv_export("shiftReferences", shift,
             "(formula: string, sheet: string, edit: any) => string");
  zxv_export("record", record, "(...pairs: any[]) => any");
  Value api = zx_props("relocate", relocate, "shiftReferences", shift);
  zxv_export("Formula", api,
             "{ relocate(formula: string, rows: number, cols: number): string; "
             "shiftReferences(formula: string, sheet: string, edit: any): string }");
}
