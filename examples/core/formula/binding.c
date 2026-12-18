#include <zx.h>

static void zx_module_init(void) {
  Value relocate = zx_import("ziran/formula/reference.c", "relocate");
  Value shift = zx_import("ziran/formula/reference.c", "shiftReferences");
  Value record = zx_get(zx_import("../../python-libs/values.c", "Values"), "record");
  zxv_export("relocate", relocate);
  zxv_export("shiftReferences", shift);
  zxv_export("record", record);
  Value api = zx_props("relocate", relocate, "shiftReferences", shift);
  zxv_export("Formula", api);
}
