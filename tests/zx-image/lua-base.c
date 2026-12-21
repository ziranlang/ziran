#include "../../modules/lua/value.h"
#include <assert.h>

static void zx_module_init(void) {
  zx_value environment = zxv_call0(zx_import("../../modules/lua/base.c", "globals"));
  zx_value ipairs = lua_table_get(environment, lua_as_bytes(zxv_string("ipairs")));
  zx_value type = lua_table_get(environment, lua_as_bytes(zxv_string("type")));
  assert(zxv_value_type(ipairs) == T_FUNCTION);
  assert(zxv_value_type(type) == T_FUNCTION);
}
