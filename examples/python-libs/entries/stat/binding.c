#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "FILE_ATTRIBUTE_DIRECTORY",
         zx_import("ziran/python-pathlib/stat", "FILE_ATTRIBUTE_DIRECTORY"));
  zx_set(api, "SF_ARCHIVED", zx_import("ziran/python-pathlib/stat", "SF_ARCHIVED"));
  zx_set(api, "SF_RESTRICTED", zx_import("ziran/python-pathlib/stat", "SF_RESTRICTED"));
  zx_set(api, "ST_SIZE", zx_import("ziran/python-pathlib/stat", "ST_SIZE"));
  zx_set(api, "S_IMODE", zx_import("ziran/python-pathlib/stat", "S_IMODE"));
  zx_set(api, "S_ISDIR", zx_import("ziran/python-pathlib/stat", "S_ISDIR"));
  zx_set(api, "S_ISFIFO", zx_import("ziran/python-pathlib/stat", "S_ISFIFO"));
  zx_set(api, "UF_HIDDEN", zx_import("ziran/python-pathlib/stat", "UF_HIDDEN"));
  zx_set(api, "filemode", zx_import("ziran/python-pathlib/stat", "filemode"));
  zxv_export("Library", api);
}
