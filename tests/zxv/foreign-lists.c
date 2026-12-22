#include <zx.h>

static Value numbers(void) {
  return zx_list(30, 10, 20);
}

static Value record(void) {
  return zx_props("zebra", 1, "apple", 2, "mid", 3);
}

static void zx_module_init(void) {
  zxv_export("numbers", zxv_callback(numbers));
  zxv_export("record", zxv_callback(record));
}
