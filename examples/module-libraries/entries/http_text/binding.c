#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_cancel = zx_import("../../../../modules/http/text.c", "cancel");
  zx_set(api, "cancel", v_cancel);
  zxv_export("cancel", v_cancel);
  Value v_executeBinary = zx_import("../../../../modules/http/text.c", "executeBinary");
  zx_set(api, "executeBinary", v_executeBinary);
  zxv_export("executeBinary", v_executeBinary);
  Value v_poll = zx_import("../../../../modules/http/text.c", "poll");
  zx_set(api, "poll", v_poll);
  zxv_export("poll", v_poll);
  Value v_pollBytes = zx_import("../../../../modules/http/text.c", "pollBytes");
  zx_set(api, "pollBytes", v_pollBytes);
  zxv_export("pollBytes", v_pollBytes);
  Value v_readBytes = zx_import("../../../../modules/http/text.c", "readBytes");
  zx_set(api, "readBytes", v_readBytes);
  zxv_export("readBytes", v_readBytes);
  Value v_start = zx_import("../../../../modules/http/text.c", "start");
  zx_set(api, "start", v_start);
  zxv_export("start", v_start);
  Value v_startBytes = zx_import("../../../../modules/http/text.c", "startBytes");
  zx_set(api, "startBytes", v_startBytes);
  zxv_export("startBytes", v_startBytes);
  zxv_export("Library", api);
}
