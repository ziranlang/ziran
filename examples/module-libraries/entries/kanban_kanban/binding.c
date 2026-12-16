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
  Value _fixture_scratch_inputs_ts_scratch =
      zx_import("../../scratch-inputs.ts", "scratch");
  zx_set(api, "_fixture_scratch_inputs_ts_scratch", _fixture_scratch_inputs_ts_scratch);
  zxv_export("_fixture_scratch_inputs_ts_scratch", _fixture_scratch_inputs_ts_scratch,
             "any");
  Value v_add = zx_import("../../../../modules/kanban/kanban.ts", "add");
  zx_set(api, "add", v_add);
  zxv_export("add", v_add, "any");
  Value v_appendLog = zx_import("../../../../modules/kanban/kanban.ts", "appendLog");
  zx_set(api, "appendLog", v_appendLog);
  zxv_export("appendLog", v_appendLog, "any");
  Value v_command = zx_import("../../../../modules/kanban/kanban.ts", "command");
  zx_set(api, "command", v_command);
  zxv_export("command", v_command, "any");
  Value v_createBoard =
      zx_import("../../../../modules/kanban/kanban.ts", "createBoard");
  zx_set(api, "createBoard", v_createBoard);
  zxv_export("createBoard", v_createBoard, "any");
  Value v_findCard = zx_import("../../../../modules/kanban/kanban.ts", "findCard");
  zx_set(api, "findCard", v_findCard);
  zxv_export("findCard", v_findCard, "any");
  Value v_loadBoard = zx_import("../../../../modules/kanban/kanban.ts", "loadBoard");
  zx_set(api, "loadBoard", v_loadBoard);
  zxv_export("loadBoard", v_loadBoard, "any");
  Value v_readCard = zx_import("../../../../modules/kanban/kanban.ts", "readCard");
  zx_set(api, "readCard", v_readCard);
  zxv_export("readCard", v_readCard, "any");
  Value v_remove = zx_import("../../../../modules/kanban/kanban.ts", "remove");
  zx_set(api, "remove", v_remove);
  zxv_export("remove", v_remove, "any");
  Value v_setBody = zx_import("../../../../modules/kanban/kanban.ts", "setBody");
  zx_set(api, "setBody", v_setBody);
  zxv_export("setBody", v_setBody, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; add: any; appendLog: any; command: "
             "any; createBoard: any; findCard: any; loadBoard: any; readCard: any; "
             "remove: any; setBody: any; _fixture_scratch_inputs_ts_scratch: any }");
}
