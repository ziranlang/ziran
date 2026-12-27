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
  Value v_ExtendViewport = zx_import("ziran/gdx/game", "ExtendViewport");
  zx_set(api, "ExtendViewport", v_ExtendViewport);
  zxv_export("ExtendViewport", v_ExtendViewport);
  Value v_FillViewport = zx_import("ziran/gdx/game", "FillViewport");
  zx_set(api, "FillViewport", v_FillViewport);
  zxv_export("FillViewport", v_FillViewport);
  Value v_FitViewport = zx_import("ziran/gdx/game", "FitViewport");
  zx_set(api, "FitViewport", v_FitViewport);
  zxv_export("FitViewport", v_FitViewport);
  Value v_GLOnlyTextureData = zx_import("ziran/gdx/game", "GLOnlyTextureData");
  zx_set(api, "GLOnlyTextureData", v_GLOnlyTextureData);
  zxv_export("GLOnlyTextureData", v_GLOnlyTextureData);
  Value v_Gdx = zx_import("ziran/gdx/game", "Gdx");
  zx_set(api, "Gdx", v_Gdx);
  zxv_export("Gdx", v_Gdx);
  Value v_HdpiUtils = zx_import("ziran/gdx/game", "HdpiUtils");
  zx_set(api, "HdpiUtils", v_HdpiUtils);
  zxv_export("HdpiUtils", v_HdpiUtils);
  Value v_ScalingViewport = zx_import("ziran/gdx/game", "ScalingViewport");
  zx_set(api, "ScalingViewport", v_ScalingViewport);
  zxv_export("ScalingViewport", v_ScalingViewport);
  Value v_ScissorStack = zx_import("ziran/gdx/game", "ScissorStack");
  zx_set(api, "ScissorStack", v_ScissorStack);
  zxv_export("ScissorStack", v_ScissorStack);
  Value v_ScreenViewport = zx_import("ziran/gdx/game", "ScreenViewport");
  zx_set(api, "ScreenViewport", v_ScreenViewport);
  zxv_export("ScreenViewport", v_ScreenViewport);
  Value v_StretchViewport = zx_import("ziran/gdx/game", "StretchViewport");
  zx_set(api, "StretchViewport", v_StretchViewport);
  zxv_export("StretchViewport", v_StretchViewport);
  zxv_export("Library", api);
}
