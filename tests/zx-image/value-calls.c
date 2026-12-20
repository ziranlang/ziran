#include <zx.h>

static double same(Value a, Value b) {
  return zxv_same(a, b);
}

static double kind(Value value) {
  return zxv_value_type(value);
}

static Value class_name(Value value) {
  return zxv_userdata_class(value);
}

static Value call(Value function, Value receiver, Value arguments) {
  return zxv_call_receiver(function, receiver, arguments);
}

static void zx_module_init(void) {
  zxv_export("same", zxv_callback(same));
  zxv_export("kind", zxv_callback(kind));
  zxv_export("className", zxv_callback(class_name));
  zxv_export("call", zxv_callback(call));
}
