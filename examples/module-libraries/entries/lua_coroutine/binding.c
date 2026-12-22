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
  Value _fixture_lua_library_c_environment =
      zx_import("../../lua-library.c", "environment");
  zx_set(api, "_fixture_lua_library_c_environment", _fixture_lua_library_c_environment);
  zxv_export("_fixture_lua_library_c_environment", _fixture_lua_library_c_environment);
  Value _fixture_lua_library_c_member = zx_import("../../lua-library.c", "member");
  zx_set(api, "_fixture_lua_library_c_member", _fixture_lua_library_c_member);
  zxv_export("_fixture_lua_library_c_member", _fixture_lua_library_c_member);
  Value v_open = zx_import("../../../../modules/lua/coroutine.c", "open");
  zx_set(api, "open", v_open);
  zxv_export("open", v_open);
  zxv_export("Library", api);
}
