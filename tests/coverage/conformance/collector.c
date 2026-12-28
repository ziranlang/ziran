#include <zx.h>

/* GC_COUNT reads live heap usage from the same collector. This also requires
 * the C executor on Web, where the browser alone cannot request collection. */
static Value collect_heap(void) {
  zxv_gc_collect();
  return zxv_number(zxv_gc_count());
}

static void zx_module_init(void) {
  zxv_export("__collectHeap", zxv_callback(collect_heap));
}
