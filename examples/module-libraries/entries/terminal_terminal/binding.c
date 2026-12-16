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
  Value _fixture_entries_terminal_terminal_inputs_ts_waitForExit =
      zx_import("../../entries/terminal_terminal/inputs.ts", "waitForExit");
  zx_set(api, "_fixture_entries_terminal_terminal_inputs_ts_waitForExit",
         _fixture_entries_terminal_terminal_inputs_ts_waitForExit);
  zxv_export("_fixture_entries_terminal_terminal_inputs_ts_waitForExit",
             _fixture_entries_terminal_terminal_inputs_ts_waitForExit, "any");
  Value _fixture_scratch_inputs_ts_scratch =
      zx_import("../../scratch-inputs.ts", "scratch");
  zx_set(api, "_fixture_scratch_inputs_ts_scratch", _fixture_scratch_inputs_ts_scratch);
  zxv_export("_fixture_scratch_inputs_ts_scratch", _fixture_scratch_inputs_ts_scratch,
             "any");
  Value v_capabilities =
      zx_import("../../../../modules/terminal/terminal.c", "capabilities");
  zx_set(api, "capabilities", v_capabilities);
  zxv_export("capabilities", v_capabilities, "any");
  Value v_close = zx_import("../../../../modules/terminal/terminal.c", "close");
  zx_set(api, "close", v_close);
  zxv_export("close", v_close, "any");
  Value v_create = zx_import("../../../../modules/terminal/terminal.c", "create");
  zx_set(api, "create", v_create);
  zxv_export("create", v_create, "any");
  Value v_dispose = zx_import("../../../../modules/terminal/terminal.c", "dispose");
  zx_set(api, "dispose", v_dispose);
  zxv_export("dispose", v_dispose, "any");
  Value v_find = zx_import("../../../../modules/terminal/terminal.c", "find");
  zx_set(api, "find", v_find);
  zxv_export("find", v_find, "any");
  Value v_open = zx_import("../../../../modules/terminal/terminal.c", "open");
  zx_set(api, "open", v_open);
  zxv_export("open", v_open, "any");
  Value v_poll = zx_import("../../../../modules/terminal/terminal.c", "poll");
  zx_set(api, "poll", v_poll);
  zxv_export("poll", v_poll, "any");
  Value v_readConfig =
      zx_import("../../../../modules/terminal/terminal.c", "readConfig");
  zx_set(api, "readConfig", v_readConfig);
  zxv_export("readConfig", v_readConfig, "any");
  Value v_readSession =
      zx_import("../../../../modules/terminal/terminal.c", "readSession");
  zx_set(api, "readSession", v_readSession);
  zxv_export("readSession", v_readSession, "any");
  Value v_writeConfig =
      zx_import("../../../../modules/terminal/terminal.c", "writeConfig");
  zx_set(api, "writeConfig", v_writeConfig);
  zxv_export("writeConfig", v_writeConfig, "any");
  Value v_writeSession =
      zx_import("../../../../modules/terminal/terminal.c", "writeSession");
  zx_set(api, "writeSession", v_writeSession);
  zxv_export("writeSession", v_writeSession, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; capabilities: any; close: any; "
             "create: any; dispose: any; find: any; open: any; poll: any; readConfig: "
             "any; readSession: any; writeConfig: any; writeSession: any; "
             "_fixture_entries_terminal_terminal_inputs_ts_waitForExit: any; "
             "_fixture_scratch_inputs_ts_scratch: any }");
}
