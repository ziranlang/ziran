#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_entityKindValid =
      zx_import("../../../../modules/mesh/entity.ts", "entityKindValid");
  zx_set(api, "entityKindValid", v_entityKindValid);
  zxv_export("entityKindValid", v_entityKindValid);
  Value v_entityRecordCollection =
      zx_import("../../../../modules/mesh/entity.ts", "entityRecordCollection");
  zx_set(api, "entityRecordCollection", v_entityRecordCollection);
  zxv_export("entityRecordCollection", v_entityRecordCollection);
  Value v_entityRecordKind =
      zx_import("../../../../modules/mesh/entity.ts", "entityRecordKind");
  zx_set(api, "entityRecordKind", v_entityRecordKind);
  zxv_export("entityRecordKind", v_entityRecordKind);
  zxv_export("Library", api);
}
