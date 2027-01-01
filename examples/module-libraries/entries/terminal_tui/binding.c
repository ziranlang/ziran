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
  Value v_box = zx_import("ziran/terminal/tui", "box");
  zx_set(api, "box", v_box);
  zxv_export("box", v_box);
  Value v_closeInput = zx_import("ziran/terminal/tui", "closeInput");
  zx_set(api, "closeInput", v_closeInput);
  zxv_export("closeInput", v_closeInput);
  Value v_closeScreen = zx_import("ziran/terminal/tui", "closeScreen");
  zx_set(api, "closeScreen", v_closeScreen);
  zxv_export("closeScreen", v_closeScreen);
  Value v_columnsOf = zx_import("ziran/terminal/tui", "columnsOf");
  zx_set(api, "columnsOf", v_columnsOf);
  zxv_export("columnsOf", v_columnsOf);
  Value v_contents = zx_import("ziran/terminal/tui", "contents");
  zx_set(api, "contents", v_contents);
  zxv_export("contents", v_contents);
  Value v_createInput = zx_import("ziran/terminal/tui", "createInput");
  zx_set(api, "createInput", v_createInput);
  zxv_export("createInput", v_createInput);
  Value v_createScreen = zx_import("ziran/terminal/tui", "createScreen");
  zx_set(api, "createScreen", v_createScreen);
  zxv_export("createScreen", v_createScreen);
  Value v_cursor = zx_import("ziran/terminal/tui", "cursor");
  zx_set(api, "cursor", v_cursor);
  zxv_export("cursor", v_cursor);
  Value v_cut = zx_import("ziran/terminal/tui", "cut");
  zx_set(api, "cut", v_cut);
  zxv_export("cut", v_cut);
  Value v_flush = zx_import("ziran/terminal/tui", "flush");
  zx_set(api, "flush", v_flush);
  zxv_export("flush", v_flush);
  Value v_frame = zx_import("ziran/terminal/tui", "frame");
  zx_set(api, "frame", v_frame);
  zxv_export("frame", v_frame);
  Value v_put = zx_import("ziran/terminal/tui", "put");
  zx_set(api, "put", v_put);
  zxv_export("put", v_put);
  Value v_read = zx_import("ziran/terminal/tui", "read");
  zx_set(api, "read", v_read);
  zxv_export("read", v_read);
  Value v_wrap = zx_import("ziran/terminal/tui", "wrap");
  zx_set(api, "wrap", v_wrap);
  zxv_export("wrap", v_wrap);
  zxv_export("Library", api);
}
