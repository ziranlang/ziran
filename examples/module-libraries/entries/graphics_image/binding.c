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
  Value v_appendRecordImage =
      zx_import("../../../../modules/graphics/image.ts", "appendRecordImage");
  zx_set(api, "appendRecordImage", v_appendRecordImage);
  zxv_export("appendRecordImage", v_appendRecordImage, "any");
  Value v_beginImage = zx_import("../../../../modules/graphics/image.ts", "beginImage");
  zx_set(api, "beginImage", v_beginImage);
  zxv_export("beginImage", v_beginImage, "any");
  Value v_cancelImage =
      zx_import("../../../../modules/graphics/image.ts", "cancelImage");
  zx_set(api, "cancelImage", v_cancelImage);
  zxv_export("cancelImage", v_cancelImage, "any");
  Value v_finishImage =
      zx_import("../../../../modules/graphics/image.ts", "finishImage");
  zx_set(api, "finishImage", v_finishImage);
  zxv_export("finishImage", v_finishImage, "any");
  Value v_pollImage = zx_import("../../../../modules/graphics/image.ts", "pollImage");
  zx_set(api, "pollImage", v_pollImage);
  zxv_export("pollImage", v_pollImage, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; appendRecordImage: any; beginImage: "
             "any; cancelImage: any; finishImage: any; pollImage: any }");
}
