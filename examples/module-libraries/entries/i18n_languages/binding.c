#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"), "(value: any) => boolean");
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"),
             "(...pairs: any[]) => any");
  Value v_languageCodes =
      zx_import("../../../../modules/i18n/languages.ts", "languageCodes");
  zx_set(api, "languageCodes", v_languageCodes);
  zxv_export("languageCodes", v_languageCodes, "any");
  Value v_systemLanguage =
      zx_import("../../../../modules/i18n/languages.ts", "systemLanguage");
  zx_set(api, "systemLanguage", v_systemLanguage);
  zxv_export("systemLanguage", v_systemLanguage, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; languageCodes: any; systemLanguage: any }");
}
