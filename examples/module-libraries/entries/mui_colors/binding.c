#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"), "(value: any) => boolean");
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"),
             "(...pairs: any[]) => any");
  Value v_contrastRatio =
      zx_import("../../../../modules/mui/colors.ts", "contrastRatio");
  zx_set(api, "contrastRatio", v_contrastRatio);
  zxv_export("contrastRatio", v_contrastRatio, "any");
  Value v_contrastText = zx_import("../../../../modules/mui/colors.ts", "contrastText");
  zx_set(api, "contrastText", v_contrastText);
  zxv_export("contrastText", v_contrastText, "any");
  Value v_createPalette =
      zx_import("../../../../modules/mui/colors.ts", "createPalette");
  zx_set(api, "createPalette", v_createPalette);
  zxv_export("createPalette", v_createPalette, "any");
  Value v_luminance = zx_import("../../../../modules/mui/colors.ts", "luminance");
  zx_set(api, "luminance", v_luminance);
  zxv_export("luminance", v_luminance, "any");
  Value v_mixColor = zx_import("../../../../modules/mui/colors.ts", "mixColor");
  zx_set(api, "mixColor", v_mixColor);
  zxv_export("mixColor", v_mixColor, "any");
  Value v_normalizeColor =
      zx_import("../../../../modules/mui/colors.ts", "normalizeColor");
  zx_set(api, "normalizeColor", v_normalizeColor);
  zxv_export("normalizeColor", v_normalizeColor, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; contrastRatio: any; contrastText: any; "
      "createPalette: any; luminance: any; mixColor: any; normalizeColor: any }");
}
