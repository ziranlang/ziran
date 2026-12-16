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
  Value v_hideTray = zx_import("../../../../modules/tray/tray.ts", "hideTray");
  zx_set(api, "hideTray", v_hideTray);
  zxv_export("hideTray", v_hideTray, "any");
  Value v_setWindowVisible =
      zx_import("../../../../modules/tray/tray.ts", "setWindowVisible");
  zx_set(api, "setWindowVisible", v_setWindowVisible);
  zxv_export("setWindowVisible", v_setWindowVisible, "any");
  Value v_showTray = zx_import("../../../../modules/tray/tray.ts", "showTray");
  zx_set(api, "showTray", v_showTray);
  zxv_export("showTray", v_showTray, "any");
  Value v_trayCapabilities =
      zx_import("../../../../modules/tray/tray.ts", "trayCapabilities");
  zx_set(api, "trayCapabilities", v_trayCapabilities);
  zxv_export("trayCapabilities", v_trayCapabilities, "any");
  Value v_trayEvents = zx_import("../../../../modules/tray/tray.ts", "trayEvents");
  zx_set(api, "trayEvents", v_trayEvents);
  zxv_export("trayEvents", v_trayEvents, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; hideTray: any; setWindowVisible: "
             "any; showTray: any; trayCapabilities: any; trayEvents: any }");
}
