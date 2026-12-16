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
  Value v_metaGet = zx_import("../../../../modules/records/records.ts", "metaGet");
  zx_set(api, "metaGet", v_metaGet);
  zxv_export("metaGet", v_metaGet, "any");
  Value v_metaSet = zx_import("../../../../modules/records/records.ts", "metaSet");
  zx_set(api, "metaSet", v_metaSet);
  zxv_export("metaSet", v_metaSet, "any");
  Value v_recordGet = zx_import("../../../../modules/records/records.ts", "recordGet");
  zx_set(api, "recordGet", v_recordGet);
  zxv_export("recordGet", v_recordGet, "any");
  Value v_recordSet = zx_import("../../../../modules/records/records.ts", "recordSet");
  zx_set(api, "recordSet", v_recordSet);
  zxv_export("recordSet", v_recordSet, "any");
  Value v_unsignedInteger =
      zx_import("../../../../modules/records/records.ts", "unsignedInteger");
  zx_set(api, "unsignedInteger", v_unsignedInteger);
  zxv_export("unsignedInteger", v_unsignedInteger, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; metaGet: any; metaSet: any; "
             "recordGet: any; recordSet: any; unsignedInteger: any }");
}
