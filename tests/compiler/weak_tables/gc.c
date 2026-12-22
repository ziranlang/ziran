#include <zx.h>

static Value collect(void) {
  zxv_gc_collect();
  return zxv_undefined();
}

static void zx_module_init(void) {
  Value v_collect = zxv_callback(collect);
  zxv_export("collect", v_collect);
}
