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
  Value _fixture_runtime_cart_c_cartridge =
      zx_import("../../runtime-cart.c", "cartridge");
  zx_set(api, "_fixture_runtime_cart_c_cartridge", _fixture_runtime_cart_c_cartridge);
  zxv_export("_fixture_runtime_cart_c_cartridge", _fixture_runtime_cart_c_cartridge);
  zx_set(api, "_subscribe", zx_import("../../async-values.c", "subscribe"));
  zxv_export("_subscribe", zx_get(api, "_subscribe"));
  Value v_play = zx_import("ziran/wasm4/index", "play");
  zx_set(api, "play", v_play);
  zxv_export("play", v_play);
  zxv_export("Library", api);
}
