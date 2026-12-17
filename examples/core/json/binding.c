#include <zx.h>

static void zx_module_init(void) {
  Value read_fn = zx_import("../../../modules/json/reader.c", "read");
  Value is_object = zx_import("../../../modules/json/json.ts", "isObject");
  Value merge_object = zx_import("../../../modules/json/json.ts", "mergeObject");
  Value record = zx_get(zx_import("../../python-libs/values.c", "Values"), "record");
  zxv_export("read", read_fn, "(text: string, options?: any) => any");
  zxv_export("record", record, "(...pairs: any[]) => any");
  Value api =
      zx_props("read", read_fn, "isObject", is_object, "mergeObject", merge_object);
  zxv_export("Json", api,
             "{ read(text: string, options?: any): any; isObject(v: any): boolean; "
             "mergeObject(a: any, b: any): any }");
}
