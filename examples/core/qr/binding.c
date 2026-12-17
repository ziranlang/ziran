#include <zx.h>

static void zx_module_init(void) {
  Value encode = zx_import("../../../modules/qr/encode.ts", "encode");
  zxv_export("encode", encode, "(text: string, level?: string) => any");
  Value api = zx_props("encode", encode);
  zxv_export("Qr", api, "{ encode(text: string, level?: string): any }");
}
