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
  Value _fixture_javascript_console_ts_consoleInput =
      zx_import("../../javascript-console.ts", "consoleInput");
  zx_set(api, "_fixture_javascript_console_ts_consoleInput",
         _fixture_javascript_console_ts_consoleInput);
  zxv_export("_fixture_javascript_console_ts_consoleInput",
             _fixture_javascript_console_ts_consoleInput);
  Value _fixture_javascript_console_ts_consoleNamespace =
      zx_import("../../javascript-console.ts", "consoleNamespace");
  zx_set(api, "_fixture_javascript_console_ts_consoleNamespace",
         _fixture_javascript_console_ts_consoleNamespace);
  zxv_export("_fixture_javascript_console_ts_consoleNamespace",
             _fixture_javascript_console_ts_consoleNamespace);
  Value v_formatConsole =
      zx_import("../../../../modules/javascript/console.c", "formatConsole");
  zx_set(api, "formatConsole", v_formatConsole);
  zxv_export("formatConsole", v_formatConsole);
  Value v_getConsole =
      zx_import("../../../../modules/javascript/console.c", "getConsole");
  zx_set(api, "getConsole", v_getConsole);
  zxv_export("getConsole", v_getConsole);
  zxv_export("Library", api);
}
