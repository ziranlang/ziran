#include <zx.h>

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "IMPORT_MAPPING",
         zx_import("../../../../modules/python/compat_pickle.c", "IMPORT_MAPPING"));
  zx_set(api, "MULTIPROCESSING_EXCEPTIONS",
         zx_import("../../../../modules/python/compat_pickle.c",
                   "MULTIPROCESSING_EXCEPTIONS"));
  zx_set(api, "NAME_MAPPING",
         zx_import("../../../../modules/python/compat_pickle.c", "NAME_MAPPING"));
  zx_set(api, "PYTHON2_EXCEPTIONS",
         zx_import("../../../../modules/python/compat_pickle.c", "PYTHON2_EXCEPTIONS"));
  zx_set(api, "PYTHON3_IMPORTERROR_EXCEPTIONS",
         zx_import("../../../../modules/python/compat_pickle.c",
                   "PYTHON3_IMPORTERROR_EXCEPTIONS"));
  zx_set(api, "PYTHON3_OSERROR_EXCEPTIONS",
         zx_import("../../../../modules/python/compat_pickle.c",
                   "PYTHON3_OSERROR_EXCEPTIONS"));
  zx_set(api, "REVERSE_IMPORT_MAPPING",
         zx_import("../../../../modules/python/compat_pickle.c",
                   "REVERSE_IMPORT_MAPPING"));
  zx_set(
      api, "REVERSE_NAME_MAPPING",
      zx_import("../../../../modules/python/compat_pickle.c", "REVERSE_NAME_MAPPING"));
  zxv_export("Library", api,
             "{ IMPORT_MAPPING: any; MULTIPROCESSING_EXCEPTIONS: any; NAME_MAPPING: "
             "any; PYTHON2_EXCEPTIONS: any; PYTHON3_IMPORTERROR_EXCEPTIONS: any; "
             "PYTHON3_OSERROR_EXCEPTIONS: any; REVERSE_IMPORT_MAPPING: any; "
             "REVERSE_NAME_MAPPING: any }");
}
