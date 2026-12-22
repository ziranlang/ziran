#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "MimeTypes", zx_import("ziran/python/mimetypes", "MimeTypes"));
  zx_set(api, "guess_file_type",
         zx_import("ziran/python/mimetypes", "guess_file_type"));
  zx_set(api, "guess_type", zx_import("ziran/python/mimetypes", "guess_type"));
  zxv_export("Library", api);
}
