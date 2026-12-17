#include <zx.h>

static void zx_module_init(void) {
  Value inspect = zx_import("../../../modules/gltf/gltf.ts", "inspect");
  Value encode = zx_import("../../../modules/text/utf8.c", "encodeUtf8");
  zxv_export("inspect", inspect, "(bytes: any) => any");
  zxv_export("encodeUtf8", encode, "(text: string) => any");
  Value api = zx_props("inspect", inspect, "encodeUtf8", encode);
  zxv_export("Gltf", api,
             "{ inspect(bytes: any): any; encodeUtf8(text: string): any }");
}
