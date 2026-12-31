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
  Value v_close = zx_import("ziran/terminal/engine", "close");
  zx_set(api, "close", v_close);
  zxv_export("close", v_close);
  Value v_colorLevel = zx_import("ziran/terminal/engine", "colorLevel");
  zx_set(api, "colorLevel", v_colorLevel);
  zxv_export("colorLevel", v_colorLevel);
  Value v_columns16 = zx_import("ziran/terminal/engine", "columns16");
  zx_set(api, "columns16", v_columns16);
  zxv_export("columns16", v_columns16);
  Value v_create = zx_import("ziran/terminal/engine", "create");
  zx_set(api, "create", v_create);
  zxv_export("create", v_create);
  Value v_feed = zx_import("ziran/terminal/engine", "feed");
  zx_set(api, "feed", v_feed);
  zxv_export("feed", v_feed);
  Value v_info = zx_import("ziran/terminal/engine", "info");
  zx_set(api, "info", v_info);
  zxv_export("info", v_info);
  Value v_key = zx_import("ziran/terminal/engine", "key");
  zx_set(api, "key", v_key);
  zxv_export("key", v_key);
  Value v_output = zx_import("ziran/terminal/engine", "output");
  zx_set(api, "output", v_output);
  zxv_export("output", v_output);
  Value v_resize = zx_import("ziran/terminal/engine", "resize");
  zx_set(api, "resize", v_resize);
  zxv_export("resize", v_resize);
  Value v_snapshot = zx_import("ziran/terminal/engine", "snapshot");
  zx_set(api, "snapshot", v_snapshot);
  zxv_export("snapshot", v_snapshot);
  Value v_utf8 = zx_import("ziran/terminal/engine", "utf8");
  zx_set(api, "utf8", v_utf8);
  zxv_export("utf8", v_utf8);
  Value v_visibleText = zx_import("ziran/terminal/engine", "visibleText");
  zx_set(api, "visibleText", v_visibleText);
  zxv_export("visibleText", v_visibleText);
  Value v_wrapEnds = zx_import("ziran/terminal/engine", "wrapEnds");
  zx_set(api, "wrapEnds", v_wrapEnds);
  zxv_export("wrapEnds", v_wrapEnds);
  Value v_wrapWords = zx_import("ziran/terminal/engine", "wrapWords");
  zx_set(api, "wrapWords", v_wrapWords);
  zxv_export("wrapWords", v_wrapWords);
  zxv_export("Library", api);
}
