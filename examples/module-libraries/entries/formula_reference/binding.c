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
  Value v_columnName =
      zx_import("../../../../modules/formula/reference.ts", "columnName");
  zx_set(api, "columnName", v_columnName);
  zxv_export("columnName", v_columnName, "any");
  Value v_findReference =
      zx_import("../../../../modules/formula/reference.ts", "findReference");
  zx_set(api, "findReference", v_findReference);
  zxv_export("findReference", v_findReference, "any");
  Value v_relocate = zx_import("../../../../modules/formula/reference.ts", "relocate");
  zx_set(api, "relocate", v_relocate);
  zxv_export("relocate", v_relocate, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; columnName: any; findReference: "
             "any; relocate: any }");
}
