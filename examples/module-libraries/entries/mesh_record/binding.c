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
  Value v_openRecordV1 =
      zx_import("../../../../modules/mesh/record.ts", "openRecordV1");
  zx_set(api, "openRecordV1", v_openRecordV1);
  zxv_export("openRecordV1", v_openRecordV1, "any");
  Value v_openRecordV2 =
      zx_import("../../../../modules/mesh/record.ts", "openRecordV2");
  zx_set(api, "openRecordV2", v_openRecordV2);
  zxv_export("openRecordV2", v_openRecordV2, "any");
  Value v_recordAAD = zx_import("../../../../modules/mesh/record.ts", "recordAAD");
  zx_set(api, "recordAAD", v_recordAAD);
  zxv_export("recordAAD", v_recordAAD, "any");
  Value v_sealRecordV1 =
      zx_import("../../../../modules/mesh/record.ts", "sealRecordV1");
  zx_set(api, "sealRecordV1", v_sealRecordV1);
  zxv_export("sealRecordV1", v_sealRecordV1, "any");
  Value v_sealRecordV2 =
      zx_import("../../../../modules/mesh/record.ts", "sealRecordV2");
  zx_set(api, "sealRecordV2", v_sealRecordV2);
  zxv_export("sealRecordV2", v_sealRecordV2, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; openRecordV1: any; openRecordV2: "
             "any; recordAAD: any; sealRecordV1: any; sealRecordV2: any }");
}
