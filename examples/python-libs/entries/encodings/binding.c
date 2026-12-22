#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "normalize_encoding",
         zx_import("ziran/python-codecs/encodings", "normalize_encoding"));
  zxv_export("Library", api);
}
