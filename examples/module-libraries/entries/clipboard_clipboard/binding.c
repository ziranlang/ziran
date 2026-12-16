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
  Value v_beginText =
      zx_import("../../../../modules/clipboard/clipboard.ts", "beginText");
  zx_set(api, "beginText", v_beginText);
  zxv_export("beginText", v_beginText, "any");
  Value v_hasText = zx_import("../../../../modules/clipboard/clipboard.ts", "hasText");
  zx_set(api, "hasText", v_hasText);
  zxv_export("hasText", v_hasText, "any");
  Value v_read = zx_import("../../../../modules/clipboard/clipboard.ts", "read");
  zx_set(api, "read", v_read);
  zxv_export("read", v_read, "any");
  Value v_write = zx_import("../../../../modules/clipboard/clipboard.ts", "write");
  zx_set(api, "write", v_write);
  zxv_export("write", v_write, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; beginText: any; hasText: any; read: "
             "any; write: any }");
}
