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
  Value v_close = zx_import("../../../../modules/terminal/engine.c", "close");
  zx_set(api, "close", v_close);
  zxv_export("close", v_close, "any");
  Value v_create = zx_import("../../../../modules/terminal/engine.c", "create");
  zx_set(api, "create", v_create);
  zxv_export("create", v_create, "any");
  Value v_feed = zx_import("../../../../modules/terminal/engine.c", "feed");
  zx_set(api, "feed", v_feed);
  zxv_export("feed", v_feed, "any");
  Value v_info = zx_import("../../../../modules/terminal/engine.c", "info");
  zx_set(api, "info", v_info);
  zxv_export("info", v_info, "any");
  Value v_key = zx_import("../../../../modules/terminal/engine.c", "key");
  zx_set(api, "key", v_key);
  zxv_export("key", v_key, "any");
  Value v_output = zx_import("../../../../modules/terminal/engine.c", "output");
  zx_set(api, "output", v_output);
  zxv_export("output", v_output, "any");
  Value v_resize = zx_import("../../../../modules/terminal/engine.c", "resize");
  zx_set(api, "resize", v_resize);
  zxv_export("resize", v_resize, "any");
  Value v_snapshot = zx_import("../../../../modules/terminal/engine.c", "snapshot");
  zx_set(api, "snapshot", v_snapshot);
  zxv_export("snapshot", v_snapshot, "any");
  Value v_utf8 = zx_import("../../../../modules/terminal/engine.c", "utf8");
  zx_set(api, "utf8", v_utf8);
  zxv_export("utf8", v_utf8, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; close: any; create: any; feed: any; info: "
      "any; key: any; output: any; resize: any; snapshot: any; utf8: any }");
}
