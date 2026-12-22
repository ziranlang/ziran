#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_columnName = zx_import("ziran/formula/reference", "columnName");
  zx_set(api, "columnName", v_columnName);
  zxv_export("columnName", v_columnName);
  Value v_findReference = zx_import("ziran/formula/reference", "findReference");
  zx_set(api, "findReference", v_findReference);
  zxv_export("findReference", v_findReference);
  Value v_relocate = zx_import("ziran/formula/reference", "relocate");
  zx_set(api, "relocate", v_relocate);
  zxv_export("relocate", v_relocate);
  Value v_rewriteSheet = zx_import("ziran/formula/reference", "rewriteSheet");
  zx_set(api, "rewriteSheet", v_rewriteSheet);
  zxv_export("rewriteSheet", v_rewriteSheet);
  Value v_shiftReferences = zx_import("ziran/formula/reference", "shiftReferences");
  zx_set(api, "shiftReferences", v_shiftReferences);
  zxv_export("shiftReferences", v_shiftReferences);
  zxv_export("Library", api);
}
