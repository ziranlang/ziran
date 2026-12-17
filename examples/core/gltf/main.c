#include <zx.h>

int main(void) {
  Value inspect = zx_import("../../../modules/gltf/gltf.ts", "inspect");
  Value encode = zx_import("../../../modules/text/utf8.c", "encodeUtf8");
  const char *json =
      "{\"asset\":{\"version\":\"2.0\"},\"nodes\":[{\"name\":\"Root\"}]}";
  Value model = zx_call(inspect, zx_call(encode, json));
  if (zxv_truth(zx_get(model, "ok"))) {
    zxv_print(zx_get(model, "nodes"));
  } else {
    zxv_print(zx_get(model, "error"));
  }
  return 0;
}
