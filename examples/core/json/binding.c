#include <zx.h>

static void zx_module_init(void) {
  Value read_fn = zx_import("ziran/json/reader.c", "read");
  Value is_object = zx_import("ziran/json/json.ts", "isObject");
  Value merge_object = zx_import("ziran/json/json.ts", "mergeObject");
  Value record = zx_get(zx_import("../../python-libs/values.c", "Values"), "record");
  zxv_export("read", read_fn);
  zxv_export("record", record);
  Value api =
      zx_props("read", read_fn, "isObject", is_object, "mergeObject", merge_object);
  zxv_export("Json", api);
}
