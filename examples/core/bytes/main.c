#include <zx.h>

int main(void) {
  Value encode_hex = zx_import("../../../modules/bytes/hex.ts", "encodeHex");
  Value decode_hex = zx_import("../../../modules/bytes/hex.ts", "decodeHex");
  Value decode_utf16 = zx_import("../../../modules/bytes/encoding.c", "decodeUtf16");
  Value text = zx_call(encode_hex, zx_list(0, 15, 128, 255));
  zxv_print(text);
  Value bytes = zx_call(decode_hex, text);
  zxv_print(zx_get(bytes, 2));
  Value decoded =
      zx_call(decode_utf16, zx_list(65, 0, 233, 0, 61, 216, 0, 222), zx_bool(1));
  zxv_print(zx_get(decoded, "text"));
  Value invalid = zx_call(decode_utf16, zx_list(0, 216), zx_bool(1));
  zxv_print(zx_get(invalid, "code"));
  return 0;
}
