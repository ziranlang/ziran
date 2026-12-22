#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "IMPORT_MAPPING",
         zx_import("ziran/python/compat_pickle", "IMPORT_MAPPING"));
  zx_set(api, "MULTIPROCESSING_EXCEPTIONS",
         zx_import("ziran/python/compat_pickle", "MULTIPROCESSING_EXCEPTIONS"));
  zx_set(api, "NAME_MAPPING", zx_import("ziran/python/compat_pickle", "NAME_MAPPING"));
  zx_set(api, "PYTHON2_EXCEPTIONS",
         zx_import("ziran/python/compat_pickle", "PYTHON2_EXCEPTIONS"));
  zx_set(api, "PYTHON3_IMPORTERROR_EXCEPTIONS",
         zx_import("ziran/python/compat_pickle", "PYTHON3_IMPORTERROR_EXCEPTIONS"));
  zx_set(api, "PYTHON3_OSERROR_EXCEPTIONS",
         zx_import("ziran/python/compat_pickle", "PYTHON3_OSERROR_EXCEPTIONS"));
  zx_set(api, "REVERSE_IMPORT_MAPPING",
         zx_import("ziran/python/compat_pickle", "REVERSE_IMPORT_MAPPING"));
  zx_set(api, "REVERSE_NAME_MAPPING",
         zx_import("ziran/python/compat_pickle", "REVERSE_NAME_MAPPING"));
  zxv_export("Library", api);
}
