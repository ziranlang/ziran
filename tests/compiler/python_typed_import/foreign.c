#include <zx.h>

static double scaled(double base, double factor) {
  return base * factor;
}

static Value select_value(Value value, double index) {
  return index == 0.5 ? value : zx_null();
}

static Value identity(Value value) {
  return value;
}

static void zx_module_init(void) {
  zxv_export("scaled", zxv_callback(scaled));
  zxv_export("selectValue", zxv_callback(select_value));
  zxv_export("identity", zxv_callback(identity));
  zxv_export("unit", zx(1));
}
