#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_beginPaste = zx_import("../../../../modules/clipboard/api.c", "beginPaste");
  zx_set(api, "beginPaste", v_beginPaste);
  zxv_export("beginPaste", v_beginPaste);
  Value v_beginText = zx_import("../../../../modules/clipboard/api.c", "beginText");
  zx_set(api, "beginText", v_beginText);
  zxv_export("beginText", v_beginText);
  Value v_hasText = zx_import("../../../../modules/clipboard/api.c", "hasText");
  zx_set(api, "hasText", v_hasText);
  zxv_export("hasText", v_hasText);
  Value v_pasteResult = zx_import("../../../../modules/clipboard/api.c", "pasteResult");
  zx_set(api, "pasteResult", v_pasteResult);
  zxv_export("pasteResult", v_pasteResult);
  Value v_read = zx_import("../../../../modules/clipboard/api.c", "read");
  zx_set(api, "read", v_read);
  zxv_export("read", v_read);
  Value v_write = zx_import("../../../../modules/clipboard/api.c", "write");
  zx_set(api, "write", v_write);
  zxv_export("write", v_write);
  zxv_export("Library", api);
}
