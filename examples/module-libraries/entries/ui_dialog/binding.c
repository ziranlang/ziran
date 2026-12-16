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
  Value v_DialogActions =
      zx_import("../../../../modules/ui/dialog.tsx", "DialogActions");
  zx_set(api, "DialogActions", v_DialogActions);
  zxv_export("DialogActions", v_DialogActions, "any");
  Value v_DialogBody = zx_import("../../../../modules/ui/dialog.tsx", "DialogBody");
  zx_set(api, "DialogBody", v_DialogBody);
  zxv_export("DialogBody", v_DialogBody, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; DialogActions: any; DialogBody: any }");
}
