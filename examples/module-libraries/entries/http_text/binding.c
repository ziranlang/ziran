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
  Value v_cancel = zx_import("../../../../modules/http/text.ts", "cancel");
  zx_set(api, "cancel", v_cancel);
  zxv_export("cancel", v_cancel, "any");
  Value v_poll = zx_import("../../../../modules/http/text.ts", "poll");
  zx_set(api, "poll", v_poll);
  zxv_export("poll", v_poll, "any");
  Value v_pollBytes = zx_import("../../../../modules/http/text.ts", "pollBytes");
  zx_set(api, "pollBytes", v_pollBytes);
  zxv_export("pollBytes", v_pollBytes, "any");
  Value v_readBytes = zx_import("../../../../modules/http/text.ts", "readBytes");
  zx_set(api, "readBytes", v_readBytes);
  zxv_export("readBytes", v_readBytes, "any");
  Value v_start = zx_import("../../../../modules/http/text.ts", "start");
  zx_set(api, "start", v_start);
  zxv_export("start", v_start, "any");
  Value v_startBytes = zx_import("../../../../modules/http/text.ts", "startBytes");
  zx_set(api, "startBytes", v_startBytes);
  zxv_export("startBytes", v_startBytes, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; cancel: any; poll: any; pollBytes: "
             "any; readBytes: any; start: any; startBytes: any }");
}
