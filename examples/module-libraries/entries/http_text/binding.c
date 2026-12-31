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
  Value v_cancel = zx_import("ziran/http/text", "cancel");
  zx_set(api, "cancel", v_cancel);
  zxv_export("cancel", v_cancel);
  Value v_dateSeconds = zx_import("ziran/http/text", "dateSeconds");
  zx_set(api, "dateSeconds", v_dateSeconds);
  zxv_export("dateSeconds", v_dateSeconds);
  Value v_executeBinary = zx_import("ziran/http/text", "executeBinary");
  zx_set(api, "executeBinary", v_executeBinary);
  zxv_export("executeBinary", v_executeBinary);
  Value v_parseEvents = zx_import("ziran/http/text", "parseEvents");
  zx_set(api, "parseEvents", v_parseEvents);
  zxv_export("parseEvents", v_parseEvents);
  Value v_poll = zx_import("ziran/http/text", "poll");
  zx_set(api, "poll", v_poll);
  zxv_export("poll", v_poll);
  Value v_pollBytes = zx_import("ziran/http/text", "pollBytes");
  zx_set(api, "pollBytes", v_pollBytes);
  zxv_export("pollBytes", v_pollBytes);
  Value v_readBytes = zx_import("ziran/http/text", "readBytes");
  zx_set(api, "readBytes", v_readBytes);
  zxv_export("readBytes", v_readBytes);
  Value v_start = zx_import("ziran/http/text", "start");
  zx_set(api, "start", v_start);
  zxv_export("start", v_start);
  Value v_startBytes = zx_import("ziran/http/text", "startBytes");
  zx_set(api, "startBytes", v_startBytes);
  zxv_export("startBytes", v_startBytes);
  zxv_export("Library", api);
}
