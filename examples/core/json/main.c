#include <zx.h>

static Value keep_text(Value text) {
  return text;
}

static void update(Value read_fn, Value is_object, Value merge_object,
                   const char *text) {
  Value check = zx_call(read_fn, text);
  if (!zxv_truth(zx_get(check, "ok"))) {
    zxv_print(zx_join(zx_get(check, "code"), " ", zx_get(check, "offset")));
    return;
  }
  Value patch = zx_get(check, "value");
  if (!zxv_truth(zx_call(is_object, patch))) {
    zxv_print(zx("Expected a settings object"));
    return;
  }
  Value saved = zx_props("theme", "dark", "size", 12);
  Value updated = zx_call(merge_object, saved, patch);
  zxv_print(zx_join(zx_get(updated, "theme"), " ", zx_get(updated, "size")));
}

int main(void) {
  Value read_fn = zx_import("../../../modules/json/reader.c", "read");
  Value is_object = zx_import("../../../modules/json/json.ts", "isObject");
  Value merge_object = zx_import("../../../modules/json/json.ts", "mergeObject");
  update(read_fn, is_object, merge_object, "{\"size\":16,}");
  update(read_fn, is_object, merge_object, "{\"size\":16}");
  Value exact = zx_call(read_fn, "{\"id\":123456789012345678901}",
                        zx_props("onNumber", zxv_callback(keep_text)));
  if (zxv_truth(zx_get(exact, "ok"))) {
    zxv_print(zx_get(zx_get(exact, "value"), "id"));
  }
  return 0;
}
