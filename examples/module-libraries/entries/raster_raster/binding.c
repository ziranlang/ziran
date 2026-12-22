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
  Value v_canvasImage = zx_import("ziran/raster/raster", "canvasImage");
  zx_set(api, "canvasImage", v_canvasImage);
  zxv_export("canvasImage", v_canvasImage);
  Value v_clearCanvas = zx_import("ziran/raster/raster", "clearCanvas");
  zx_set(api, "clearCanvas", v_clearCanvas);
  zxv_export("clearCanvas", v_clearCanvas);
  Value v_createCanvas = zx_import("ziran/raster/raster", "createCanvas");
  zx_set(api, "createCanvas", v_createCanvas);
  zxv_export("createCanvas", v_createCanvas);
  Value v_drawText = zx_import("ziran/raster/raster", "drawText");
  zx_set(api, "drawText", v_drawText);
  zxv_export("drawText", v_drawText);
  Value v_freeCanvas = zx_import("ziran/raster/raster", "freeCanvas");
  zx_set(api, "freeCanvas", v_freeCanvas);
  zxv_export("freeCanvas", v_freeCanvas);
  zxv_export("Library", api);
}
