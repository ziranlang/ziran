/* Generic callback observations; frontend clients contain every SDK call. */
#include <zx.h>

static Value attempt(Value context, Value args) {
  (void)context;
  return zxv_protect(zx_get(args, 0));
}

static Value raise_value(Value context, Value args) {
  (void)context;
  zxv_throw(zx_get(args, 0));
  return zx_undefined();
}

static void zx_module_init(void) {
  zxv_export("attempt", zxv_bind(attempt, zx_null()),
             "(callback: () => any) => [boolean, any]");
  zxv_export("raiseValue", zxv_bind(raise_value, zx_null()), "(value: any) => any");
}
