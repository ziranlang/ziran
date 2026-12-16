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
  Value v_cancel = zx_import("../../../../modules/files/transfer.ts", "cancel");
  zx_set(api, "cancel", v_cancel);
  zxv_export("cancel", v_cancel, "any");
  Value v_exportFile = zx_import("../../../../modules/files/transfer.ts", "exportFile");
  zx_set(api, "exportFile", v_exportFile);
  zxv_export("exportFile", v_exportFile, "any");
  Value v_importFile = zx_import("../../../../modules/files/transfer.ts", "importFile");
  zx_set(api, "importFile", v_importFile);
  zxv_export("importFile", v_importFile, "any");
  Value v_importStream =
      zx_import("../../../../modules/files/transfer.ts", "importStream");
  zx_set(api, "importStream", v_importStream);
  zxv_export("importStream", v_importStream, "any");
  Value v_poll = zx_import("../../../../modules/files/transfer.ts", "poll");
  zx_set(api, "poll", v_poll);
  zxv_export("poll", v_poll, "any");
  zxv_export("Library", api,
             "{ _isUndefined(value: any): boolean; cancel: any; exportFile: any; "
             "importFile: any; importStream: any; poll: any }");
}
