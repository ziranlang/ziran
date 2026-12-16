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
  Value v_GuiGetState = zx_import("../../../../modules/raylib/raygui.c", "GuiGetState");
  zx_set(api, "GuiGetState", v_GuiGetState);
  zxv_export("GuiGetState", v_GuiGetState, "any");
  Value v_GuiGetStyle = zx_import("../../../../modules/raylib/raygui.c", "GuiGetStyle");
  zx_set(api, "GuiGetStyle", v_GuiGetStyle);
  zxv_export("GuiGetStyle", v_GuiGetStyle, "any");
  Value v_GuiIsLocked = zx_import("../../../../modules/raylib/raygui.c", "GuiIsLocked");
  zx_set(api, "GuiIsLocked", v_GuiIsLocked);
  zxv_export("GuiIsLocked", v_GuiIsLocked, "any");
  Value v_GuiLock = zx_import("../../../../modules/raylib/raygui.c", "GuiLock");
  zx_set(api, "GuiLock", v_GuiLock);
  zxv_export("GuiLock", v_GuiLock, "any");
  Value v_GuiSetState = zx_import("../../../../modules/raylib/raygui.c", "GuiSetState");
  zx_set(api, "GuiSetState", v_GuiSetState);
  zxv_export("GuiSetState", v_GuiSetState, "any");
  Value v_GuiSetStyle = zx_import("../../../../modules/raylib/raygui.c", "GuiSetStyle");
  zx_set(api, "GuiSetStyle", v_GuiSetStyle);
  zxv_export("GuiSetStyle", v_GuiSetStyle, "any");
  Value v_GuiUnlock = zx_import("../../../../modules/raylib/raygui.c", "GuiUnlock");
  zx_set(api, "GuiUnlock", v_GuiUnlock);
  zxv_export("GuiUnlock", v_GuiUnlock, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; GuiGetState: any; GuiGetStyle: any; "
             "GuiIsLocked: any; GuiLock: any; GuiSetState: any; GuiSetStyle: any; "
             "GuiUnlock: any }");
}
