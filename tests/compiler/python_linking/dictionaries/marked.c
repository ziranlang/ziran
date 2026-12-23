/* A package whose records become dictionaries. */
#include <zx.h>

static Value load(Value context, Value args) {
  (void)context;
  (void)args;
  return zx_props("a", 1, "b", zx_props("c", 2));
}

static void zx_module_init(void) {
  Value f = zxv_bind(load, zx_null());
  zxv_set(f, zx("$zx_json"), zx_bool(1));
  zxv_export("load", f);
}
