#include <zx.h>

static void zx_module_init(void) {
  Value create = zx_import("../../../modules/i18n/i18n.ts", "createI18n");
  zxv_export("createI18n", create, "(catalogs: any) => any");
  Value api = zx_props("createI18n", create);
  zxv_export("I18n", api, "{ createI18n(catalogs: any): any }");
}
