#include <zx.h>

static Value deliver(Value completed, Value value) {
  return zxv_call1(completed, value);
}

static Value rejected(Value completed, Value error) {
  (void)completed;
  zxv_throw(error);
  return zxv_undefined();
}

static void subscribe(Value promise, Value completed) {
  zxv_awaitable_react(promise, zxv_callback(deliver), zxv_callback(rejected),
                      completed);
}

static void zx_module_init(void) {
  zxv_export("subscribe", zxv_callback(subscribe));
}
