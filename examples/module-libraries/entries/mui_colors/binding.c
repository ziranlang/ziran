#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_contrastRatio = zx_import("ziran/mui/colors", "contrastRatio");
  zx_set(api, "contrastRatio", v_contrastRatio);
  zxv_export("contrastRatio", v_contrastRatio);
  Value v_contrastText = zx_import("ziran/mui/colors", "contrastText");
  zx_set(api, "contrastText", v_contrastText);
  zxv_export("contrastText", v_contrastText);
  Value v_createPalette = zx_import("ziran/mui/colors", "createPalette");
  zx_set(api, "createPalette", v_createPalette);
  zxv_export("createPalette", v_createPalette);
  Value v_luminance = zx_import("ziran/mui/colors", "luminance");
  zx_set(api, "luminance", v_luminance);
  zxv_export("luminance", v_luminance);
  Value v_mixColor = zx_import("ziran/mui/colors", "mixColor");
  zx_set(api, "mixColor", v_mixColor);
  zxv_export("mixColor", v_mixColor);
  Value v_normalizeColor = zx_import("ziran/mui/colors", "normalizeColor");
  zx_set(api, "normalizeColor", v_normalizeColor);
  zxv_export("normalizeColor", v_normalizeColor);
  zxv_export("Library", api);
}
