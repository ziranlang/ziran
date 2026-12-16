#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "MimeTypes",
         zx_import("../../../../modules/python/mimetypes.c", "MimeTypes"));
  zx_set(api, "guess_file_type",
         zx_import("../../../../modules/python/mimetypes.c", "guess_file_type"));
  zx_set(api, "guess_type",
         zx_import("../../../../modules/python/mimetypes.c", "guess_type"));
  zxv_export("Library", api,
             "{ MimeTypes: any; guess_file_type: any; guess_type: any }");
}
