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
  Value v_canvasImage =
      zx_import("../../../../modules/raster/raster.ts", "canvasImage");
  zx_set(api, "canvasImage", v_canvasImage);
  zxv_export("canvasImage", v_canvasImage, "any");
  Value v_clearCanvas =
      zx_import("../../../../modules/raster/raster.ts", "clearCanvas");
  zx_set(api, "clearCanvas", v_clearCanvas);
  zxv_export("clearCanvas", v_clearCanvas, "any");
  Value v_createCanvas =
      zx_import("../../../../modules/raster/raster.ts", "createCanvas");
  zx_set(api, "createCanvas", v_createCanvas);
  zxv_export("createCanvas", v_createCanvas, "any");
  Value v_drawText = zx_import("../../../../modules/raster/raster.ts", "drawText");
  zx_set(api, "drawText", v_drawText);
  zxv_export("drawText", v_drawText, "any");
  Value v_freeCanvas = zx_import("../../../../modules/raster/raster.ts", "freeCanvas");
  zx_set(api, "freeCanvas", v_freeCanvas);
  zxv_export("freeCanvas", v_freeCanvas, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; canvasImage: any; clearCanvas: any; "
             "createCanvas: any; drawText: any; freeCanvas: any }");
}
