#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_scrollBegin =
      zx_import("../../../../modules/ui/scroll-motion.ts", "scrollBegin");
  zx_set(api, "scrollBegin", v_scrollBegin);
  zxv_export("scrollBegin", v_scrollBegin);
  Value v_scrollDrag =
      zx_import("../../../../modules/ui/scroll-motion.ts", "scrollDrag");
  zx_set(api, "scrollDrag", v_scrollDrag);
  zxv_export("scrollDrag", v_scrollDrag);
  Value v_scrollMotion =
      zx_import("../../../../modules/ui/scroll-motion.ts", "scrollMotion");
  zx_set(api, "scrollMotion", v_scrollMotion);
  zxv_export("scrollMotion", v_scrollMotion);
  Value v_scrollTo = zx_import("../../../../modules/ui/scroll-motion.ts", "scrollTo");
  zx_set(api, "scrollTo", v_scrollTo);
  zxv_export("scrollTo", v_scrollTo);
  zxv_export("Library", api);
}
