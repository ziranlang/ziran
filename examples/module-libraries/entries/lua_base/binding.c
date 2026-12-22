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
  Value v_globals = zx_import("../../../../modules/lua/base.c", "globals");
  zx_set(api, "globals", v_globals);
  zxv_export("globals", v_globals);
  Value v_rawequal = zx_import("../../../../modules/lua/base.c", "rawequal");
  zx_set(api, "rawequal", v_rawequal);
  zxv_export("rawequal", v_rawequal);
  Value v_select = zx_import("../../../../modules/lua/base.c", "select");
  zx_set(api, "select", v_select);
  zxv_export("select", v_select);
  Value v_tonumber = zx_import("../../../../modules/lua/base.c", "tonumber");
  zx_set(api, "tonumber", v_tonumber);
  zxv_export("tonumber", v_tonumber);
  Value v_tostring = zx_import("../../../../modules/lua/base.c", "tostring");
  zx_set(api, "tostring", v_tostring);
  zxv_export("tostring", v_tostring);
  Value v_type = zx_import("../../../../modules/lua/base.c", "type");
  zx_set(api, "type", v_type);
  zxv_export("type", v_type);
  zxv_export("Library", api);
}
