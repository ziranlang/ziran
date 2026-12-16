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
  Value v_Card = zx_import("../../../../modules/mui/material.ts", "Card");
  zx_set(api, "Card", v_Card);
  zxv_export("Card", v_Card, "any");
  Value v_Divider = zx_import("../../../../modules/mui/material.ts", "Divider");
  zx_set(api, "Divider", v_Divider);
  zxv_export("Divider", v_Divider, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; Card: any; Divider: any }");
}
