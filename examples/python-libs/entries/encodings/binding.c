#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(
      api, "normalize_encoding",
      zx_import("../../../../modules/python-codecs/encodings.c", "normalize_encoding"));
  zxv_export("Library", api, "{ normalize_encoding: any }");
}
