#include <zx.h>

static void zx_module_init(void) {
  Value valid = zx_import("ziran/app/links.c", "validLinkName");
  Value encode = zx_import("ziran/app/links.c", "encodeLinkEdit");
  Value record = zx_get(zx_import("../../python-libs/values.c", "Values"), "record");
  zxv_export("validLinkName", valid);
  zxv_export("encodeLinkEdit", encode);
  zxv_export("record", record);
  Value api =
      zx_props("validLinkName", valid, "encodeLinkEdit", encode, "record", record);
  zxv_export("Links", api);
}
