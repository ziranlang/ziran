#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_clearPage = zx_import("../../../../modules/paint/paint.ts", "clearPage");
  zx_set(api, "clearPage", v_clearPage);
  zxv_export("clearPage", v_clearPage);
  Value v_colorAt = zx_import("../../../../modules/paint/paint.ts", "colorAt");
  zx_set(api, "colorAt", v_colorAt);
  zxv_export("colorAt", v_colorAt);
  Value v_fill = zx_import("../../../../modules/paint/paint.ts", "fill");
  zx_set(api, "fill", v_fill);
  zxv_export("fill", v_fill);
  Value v_forgetHistory =
      zx_import("../../../../modules/paint/paint.ts", "forgetHistory");
  zx_set(api, "forgetHistory", v_forgetHistory);
  zxv_export("forgetHistory", v_forgetHistory);
  Value v_loadDocument =
      zx_import("../../../../modules/paint/paint.ts", "loadDocument");
  zx_set(api, "loadDocument", v_loadDocument);
  zxv_export("loadDocument", v_loadDocument);
  Value v_openScene = zx_import("../../../../modules/paint/paint.ts", "openScene");
  zx_set(api, "openScene", v_openScene);
  zxv_export("openScene", v_openScene);
  Value v_pageState = zx_import("../../../../modules/paint/paint.ts", "pageState");
  zx_set(api, "pageState", v_pageState);
  zxv_export("pageState", v_pageState);
  Value v_remember = zx_import("../../../../modules/paint/paint.ts", "remember");
  zx_set(api, "remember", v_remember);
  zxv_export("remember", v_remember);
  Value v_saveDocument =
      zx_import("../../../../modules/paint/paint.ts", "saveDocument");
  zx_set(api, "saveDocument", v_saveDocument);
  zxv_export("saveDocument", v_saveDocument);
  Value v_setStory = zx_import("../../../../modules/paint/paint.ts", "setStory");
  zx_set(api, "setStory", v_setStory);
  zxv_export("setStory", v_setStory);
  Value v_undo = zx_import("../../../../modules/paint/paint.ts", "undo");
  zx_set(api, "undo", v_undo);
  zxv_export("undo", v_undo);
  zxv_export("Library", api);
}
