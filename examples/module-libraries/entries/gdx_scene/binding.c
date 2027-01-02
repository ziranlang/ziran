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
  Value _fixture_gdx_inputs_ts_application =
      zx_import("../../gdx-inputs.ts", "application");
  zx_set(api, "_fixture_gdx_inputs_ts_application", _fixture_gdx_inputs_ts_application);
  zxv_export("_fixture_gdx_inputs_ts_application", _fixture_gdx_inputs_ts_application);
  Value v_Actions = zx_import("ziran/gdx/scene", "Actions");
  zx_set(api, "Actions", v_Actions);
  zxv_export("Actions", v_Actions);
  Value v_Actor = zx_import("ziran/gdx/scene", "Actor");
  zx_set(api, "Actor", v_Actor);
  zxv_export("Actor", v_Actor);
  Value v_Cell = zx_import("ziran/gdx/scene", "Cell");
  zx_set(api, "Cell", v_Cell);
  zxv_export("Cell", v_Cell);
  Value v_Container = zx_import("ziran/gdx/scene", "Container");
  zx_set(api, "Container", v_Container);
  zxv_export("Container", v_Container);
  Value v_DragListener = zx_import("ziran/gdx/scene", "DragListener");
  zx_set(api, "DragListener", v_DragListener);
  zxv_export("DragListener", v_DragListener);
  Value v_Event = zx_import("ziran/gdx/scene", "Event");
  zx_set(api, "Event", v_Event);
  zxv_export("Event", v_Event);
  Value v_Fixed = zx_import("ziran/gdx/scene", "Fixed");
  zx_set(api, "Fixed", v_Fixed);
  zxv_export("Fixed", v_Fixed);
  Value v_Group = zx_import("ziran/gdx/scene", "Group");
  zx_set(api, "Group", v_Group);
  zxv_export("Group", v_Group);
  Value v_HorizontalGroup = zx_import("ziran/gdx/scene", "HorizontalGroup");
  zx_set(api, "HorizontalGroup", v_HorizontalGroup);
  zxv_export("HorizontalGroup", v_HorizontalGroup);
  Value v_InputEvent = zx_import("ziran/gdx/scene", "InputEvent");
  zx_set(api, "InputEvent", v_InputEvent);
  zxv_export("InputEvent", v_InputEvent);
  Value v_MoveByAction = zx_import("ziran/gdx/scene", "MoveByAction");
  zx_set(api, "MoveByAction", v_MoveByAction);
  zxv_export("MoveByAction", v_MoveByAction);
  Value v_ScrollPane = zx_import("ziran/gdx/scene", "ScrollPane");
  zx_set(api, "ScrollPane", v_ScrollPane);
  zxv_export("ScrollPane", v_ScrollPane);
  Value v_Table = zx_import("ziran/gdx/scene", "Table");
  zx_set(api, "Table", v_Table);
  zxv_export("Table", v_Table);
  Value v_Type = zx_import("ziran/gdx/scene", "Type");
  zx_set(api, "Type", v_Type);
  zxv_export("Type", v_Type);
  Value v_Value = zx_import("ziran/gdx/scene", "Value");
  zx_set(api, "Value", v_Value);
  zxv_export("Value", v_Value);
  Value v_VerticalGroup = zx_import("ziran/gdx/scene", "VerticalGroup");
  zx_set(api, "VerticalGroup", v_VerticalGroup);
  zxv_export("VerticalGroup", v_VerticalGroup);
  Value v_Widget = zx_import("ziran/gdx/scene", "Widget");
  zx_set(api, "Widget", v_Widget);
  zxv_export("Widget", v_Widget);
  Value v_WidgetGroup = zx_import("ziran/gdx/scene", "WidgetGroup");
  zx_set(api, "WidgetGroup", v_WidgetGroup);
  zxv_export("WidgetGroup", v_WidgetGroup);
  zxv_export("Library", api);
}
