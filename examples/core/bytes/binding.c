#include <zx.h>

static void zx_module_init(void) {
  Value encode_hex = zx_import("ziran/bytes/hex.ts", "encodeHex");
  Value decode_hex = zx_import("ziran/bytes/hex.ts", "decodeHex");
  Value decode_utf16 = zx_import("ziran/bytes/encoding.c", "decodeUtf16");
  zxv_export("decodeUtf16", decode_utf16);
  Value api = zx_props("encodeHex", encode_hex, "decodeHex", decode_hex, "decodeUtf16",
                       decode_utf16);
  zxv_export("Bytes", api);
}
