#include <zx.h>

int main(void) {
  Value gzip = zx_import("../../../modules/zip/zlib.c", "gzipSync");
  Value gunzip = zx_import("../../../modules/zip/zlib.c", "gunzipSync");
  Value bytes = zxv_new_bytes(zx_list(0, 255, 65, 66));
  Value packed = zx_call(gzip, bytes, zx_props("level", 6));
  Value original = zx_call(gunzip, packed, zx_props("maxOutputLength", 4));
  zxv_print(zx(zx_length(original)));
  zxv_print(zx_get(original, 1));
  return 0;
}
