#include <zx.h>

static void zx_module_init(void) {
  Value inspect = zx_import("ziran/gltf/gltf.ts", "inspect");
  Value encode = zx_import("ziran/text/utf8.c", "encodeUtf8");
  zxv_export("inspect", inspect);
  zxv_export("encodeUtf8", encode);
  Value api = zx_props("inspect", inspect, "encodeUtf8", encode);
  zxv_export("Gltf", api);
}
