#include <zx.h>

static void zx_module_init(void) {
  Value encode_hex = zx_import("../../../modules/bytes/hex.ts", "encodeHex");
  Value decode_hex = zx_import("../../../modules/bytes/hex.ts", "decodeHex");
  Value decode_utf16 = zx_import("../../../modules/bytes/encoding.c", "decodeUtf16");
  zxv_export("decodeUtf16", decode_utf16, "(bytes: any, littleEndian: boolean) => any");
  Value api = zx_props("encodeHex", encode_hex, "decodeHex", decode_hex, "decodeUtf16",
                       decode_utf16);
  zxv_export("Bytes", api,
             "{ encodeHex(bytes: any): string; decodeHex(text: string): any; "
             "decodeUtf16(bytes: any, littleEndian: boolean): any }");
}
