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
  Value v_eventUrl = zx_import("../../../../modules/mesh/events.ts", "eventUrl");
  zx_set(api, "eventUrl", v_eventUrl);
  zxv_export("eventUrl", v_eventUrl, "any");
  Value v_parseRemoteEvent =
      zx_import("../../../../modules/mesh/events.ts", "parseRemoteEvent");
  zx_set(api, "parseRemoteEvent", v_parseRemoteEvent);
  zxv_export("parseRemoteEvent", v_parseRemoteEvent, "any");
  zxv_export(
      "Library", api,
      "{ _isUndefined(value: any): boolean; eventUrl: any; parseRemoteEvent: any }");
}
