/* Lua libraries register in Lua's own globals table. The examples open the real
 * library, then read one of its members from that table. */
#include <zx.h>

static Value environment(void) {
  return zx_call(zx_import("ziran/lua/base", "globals"));
}

/* The package library needs the base library's error function first. */
static Value package_environment(void) {
  Value table = environment();
  zx_call(zx_import("ziran/lua/base", "install"), table, zx("error"),
          zx_import("ziran/lua/base", "error"));
  return table;
}

static Value member(Value library, Value name) {
  Value rawget = zx_import("ziran/lua/base", "rawget");
  return zx_call(rawget, zx_call(rawget, environment(), library), name);
}

static void zx_module_init(void) {
  zxv_export("environment", zxv_callback(environment));
  zxv_export("packageEnvironment", zxv_callback(package_environment));
  zxv_export("member", zxv_callback(member));
  zxv_export("rawget", zx_import("ziran/lua/base", "rawget"));
}
