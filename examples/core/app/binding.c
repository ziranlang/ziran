#include <zx.h>

static void zx_module_init(void) {
  Value valid = zx_import("../../../modules/app/links.c", "validLinkName");
  Value encode = zx_import("../../../modules/app/links.c", "encodeLinkEdit");
  Value record = zx_get(zx_import("../../python-libs/values.c", "Values"), "record");
  zxv_export("validLinkName", valid, "(name: string) => boolean");
  zxv_export("encodeLinkEdit", encode, "(edit: any) => string");
  zxv_export("record", record, "(...pairs: any[]) => any");
  Value api =
      zx_props("validLinkName", valid, "encodeLinkEdit", encode, "record", record);
  zxv_export("Links", api,
             "{ validLinkName(name: string): boolean; encodeLinkEdit(edit: any): "
             "string; record(...pairs: any[]): any }");
}
