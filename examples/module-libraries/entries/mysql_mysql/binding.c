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
  Value v_mysql_escape_string = zx_import("ziran/mysql/mysql", "mysql_escape_string");
  zx_set(api, "mysql_escape_string", v_mysql_escape_string);
  zxv_export("mysql_escape_string", v_mysql_escape_string);
  Value v_mysql_hex_string = zx_import("ziran/mysql/mysql", "mysql_hex_string");
  zx_set(api, "mysql_hex_string", v_mysql_hex_string);
  zxv_export("mysql_hex_string", v_mysql_hex_string);
  zxv_export("Library", api);
}
