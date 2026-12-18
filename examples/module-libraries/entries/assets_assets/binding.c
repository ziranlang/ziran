#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_asset = zx_import("../../../../modules/assets/assets.ts", "asset");
  zx_set(api, "asset", v_asset);
  zxv_export("asset", v_asset);
  Value v_assetText = zx_import("../../../../modules/assets/assets.ts", "assetText");
  zx_set(api, "assetText", v_assetText);
  zxv_export("assetText", v_assetText);
  zxv_export("Library", api);
}
