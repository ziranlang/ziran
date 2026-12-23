#include <zx.h>

/* Kilobytes in use after everything unreachable is gone. */
static Value used(void) {
  zxv_gc_collect();
  return zxv_number(zxv_gc_count());
}

static void zx_module_init(void) {
  zxv_export("used", zxv_callback(used));
}
