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
  Value v_Actor = zx_import("ziran/gdx/scene", "Actor");
  zx_set(api, "Actor", v_Actor);
  zxv_export("Actor", v_Actor);
  Value v_Event = zx_import("ziran/gdx/scene", "Event");
  zx_set(api, "Event", v_Event);
  zxv_export("Event", v_Event);
  Value v_Group = zx_import("ziran/gdx/scene", "Group");
  zx_set(api, "Group", v_Group);
  zxv_export("Group", v_Group);
  Value v_InputEvent = zx_import("ziran/gdx/scene", "InputEvent");
  zx_set(api, "InputEvent", v_InputEvent);
  zxv_export("InputEvent", v_InputEvent);
  Value v_Type = zx_import("ziran/gdx/scene", "Type");
  zx_set(api, "Type", v_Type);
  zxv_export("Type", v_Type);
  zxv_export("Library", api);
}
