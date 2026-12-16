// Generic receiver-preserving Promise invocation for Lua callbacks.
#include <zx.h>

static Value subscribe(Value promise, Value completed) {
  return zx_method(promise, "then", completed);
}

static void zx_module_init(void) {
  zxv_export("subscribe", zxv_callback(subscribe),
             "(promise: any, completed: any) => any");
}
