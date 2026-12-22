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
  Value _fixture_lua_library_c_rawget = zx_import("../../lua-library.c", "rawget");
  zx_set(api, "_fixture_lua_library_c_rawget", _fixture_lua_library_c_rawget);
  zxv_export("_fixture_lua_library_c_rawget", _fixture_lua_library_c_rawget);
  Value v_decode = zx_import("ziran/lua/json", "decode");
  zx_set(api, "decode", v_decode);
  zxv_export("decode", v_decode);
  zxv_export("Library", api);
}
