#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  zx_set(api, "_cell", zx_import("../../state.c", "cell"));
  zxv_export("_cell", zx_get(api, "_cell"));
  Value v_Carousel = zx_import("../../../../modules/mui/carousel.tsx", "Carousel");
  zx_set(api, "Carousel", v_Carousel);
  zxv_export("Carousel", v_Carousel);
  Value v_carouselState =
      zx_import("../../../../modules/mui/carousel.tsx", "carouselState");
  zx_set(api, "carouselState", v_carouselState);
  zxv_export("carouselState", v_carouselState);
  zxv_export("Library", api);
}
