#include <zx.h>

static void zx_module_init(void) {
  zxv_export("Module0", zx_import("./entries/queue/binding.c", "Library"), "any");
  zxv_export("Module1", zx_import("./entries/_queue/binding.c", "Library"), "any");
  zxv_export("Module2", zx_import("./entries/codecs/binding.c", "Library"), "any");
  zxv_export("Module3", zx_import("./entries/_codecs/binding.c", "Library"), "any");
  zxv_export("Module4", zx_import("./entries/encodings/binding.c", "Library"), "any");
  zxv_export("Module5", zx_import("./entries/contextvars/binding.c", "Library"), "any");
  zxv_export("Module6", zx_import("./entries/_contextvars/binding.c", "Library"),
             "any");
  zxv_export("Module7", zx_import("./entries/io/binding.c", "Library"), "any");
  zxv_export("Module8", zx_import("./entries/_io/binding.c", "Library"), "any");
  zxv_export("Module9", zx_import("./entries/_pyio/binding.c", "Library"), "any");
  zxv_export("Module10", zx_import("./entries/_stat/binding.c", "Library"), "any");
  zxv_export("Module11", zx_import("./entries/calendar/binding.c", "Library"), "any");
  zxv_export("Module12", zx_import("./entries/stat/binding.c", "Library"), "any");
  zxv_export("Module13", zx_import("./entries/html/binding.c", "Library"), "any");
  zxv_export("Module14", zx_import("./entries/_compat_pickle/binding.c", "Library"),
             "any");
  zxv_export("Module15", zx_import("./entries/_opcode_metadata/binding.c", "Library"),
             "any");
  zxv_export("Module16", zx_import("./entries/keyword/binding.c", "Library"), "any");
  zxv_export("Module17", zx_import("./entries/colorsys/binding.c", "Library"), "any");
  zxv_export("Module18", zx_import("./entries/fnmatch/binding.c", "Library"), "any");
  zxv_export("Module19", zx_import("./entries/shlex/binding.c", "Library"), "any");
  zxv_export("Module20", zx_import("./entries/difflib/binding.c", "Library"), "any");
  zxv_export("Module21", zx_import("./entries/_string/binding.c", "Library"), "any");
  zxv_export("Module22", zx_import("./entries/_json/binding.c", "Library"), "any");
  zxv_export("Module23", zx_import("./entries/textwrap/binding.c", "Library"), "any");
  zxv_export("Module24", zx_import("./entries/genericpath/binding.c", "Library"),
             "any");
  zxv_export("Module25", zx_import("./entries/_bisect/binding.c", "Library"), "any");
  zxv_export("Module26", zx_import("./entries/_collections/binding.c", "Library"),
             "any");
  zxv_export("Module27", zx_import("./entries/_csv/binding.c", "Library"), "any");
  zxv_export("Module28", zx_import("./entries/_datetime/binding.c", "Library"), "any");
  zxv_export("Module29", zx_import("./entries/_functools/binding.c", "Library"), "any");
  zxv_export("Module30", zx_import("./entries/_heapq/binding.c", "Library"), "any");
  zxv_export("Module31", zx_import("./entries/_operator/binding.c", "Library"), "any");
  zxv_export("Module32", zx_import("./entries/_pydatetime/binding.c", "Library"),
             "any");
  zxv_export("Module33", zx_import("./entries/_random/binding.c", "Library"), "any");
  zxv_export("Module34", zx_import("./entries/_struct/binding.c", "Library"), "any");
  zxv_export("Module35", zx_import("./entries/operator/binding.c", "Library"), "any");
  zxv_export("Module36", zx_import("./entries/csv/binding.c", "Library"), "any");
  zxv_export("Module37", zx_import("./entries/zlib/binding.c", "Library"), "any");
  zxv_export("Module38", zx_import("./entries/gzip/binding.c", "Library"), "any");
  zxv_export("Module39", zx_import("./entries/binascii/binding.c", "Library"), "any");
  zxv_export("Module40", zx_import("./entries/PIL/binding.c", "Library"), "any");
  zxv_export("Module41", zx_import("./entries/yaml/binding.c", "Library"), "any");
  zxv_export("Module42", zx_import("./entries/re/binding.c", "Library"), "any");
  zxv_export("Module43", zx_import("./entries/pathlib/binding.c", "Library"), "any");
  zxv_export("Module44", zx_import("./entries/os_path/binding.c", "Library"), "any");
  zxv_export("Module45", zx_import("./entries/posixpath/binding.c", "Library"), "any");
  zxv_export("Module46", zx_import("./entries/collections/binding.c", "Library"),
             "any");
  zxv_export("Module47", zx_import("./entries/heapq/binding.c", "Library"), "any");
  zxv_export("Module48", zx_import("./entries/bisect/binding.c", "Library"), "any");
  zxv_export("Module49", zx_import("./entries/datetime/binding.c", "Library"), "any");
  zxv_export("Module50", zx_import("./entries/struct/binding.c", "Library"), "any");
  zxv_export("Module51", zx_import("./entries/base64/binding.c", "Library"), "any");
  zxv_export("Module52", zx_import("./entries/random/binding.c", "Library"), "any");
  zxv_export("Module53", zx_import("./entries/statistics/binding.c", "Library"), "any");
  zxv_export("Module54", zx_import("./entries/requests/binding.c", "Library"), "any");
  zxv_export("Module55", zx_import("./entries/urllib_parse/binding.c", "Library"),
             "any");
  zxv_export("Module56", zx_import("./entries/numpy/binding.c", "Library"), "any");
  zxv_export("Module57", zx_import("./entries/numpy_linalg/binding.c", "Library"),
             "any");
  zxv_export("Module58", zx_import("./entries/itertools/binding.c", "Library"), "any");
  zxv_export("Module59", zx_import("./entries/functools/binding.c", "Library"), "any");
  zxv_export("Module60", zx_import("./entries/argparse/binding.c", "Library"), "any");
  zxv_export("Module61", zx_import("./entries/tkinter/binding.c", "Library"), "any");
  zxv_export("Module62", zx_import("./entries/tkinter_ttk/binding.c", "Library"),
             "any");
  zxv_export("Module63", zx_import("./entries/tkinter_messagebox/binding.c", "Library"),
             "any");
  zxv_export("Module64", zx_import("./entries/hashlib/binding.c", "Library"), "any");
  zxv_export("Module65", zx_import("./entries/_sha3/binding.c", "Library"), "any");
  zxv_export("Module66", zx_import("./entries/mimetypes/binding.c", "Library"), "any");
  zxv_export("Module67", zx_import("./entries/_blake2/binding.c", "Library"), "any");
  zxv_export("Module68", zx_import("./entries/hmac/binding.c", "Library"), "any");
  zxv_export("Module69", zx_import("./entries/secrets/binding.c", "Library"), "any");
  zxv_export("Module70", zx_import("./entries/builtins_buffers/binding.c", "Library"),
             "any");
  zxv_export("Module71", zx_import("./entries/builtins_io/binding.c", "Library"),
             "any");
  zxv_export("Module72",
             zx_import("./entries/builtins_exceptions/binding.c", "Library"), "any");
  zxv_export("Module73", zx_import("./entries/builtins_slices/binding.c", "Library"),
             "any");
  zxv_export("Module74",
             zx_import("./entries/builtins_descriptors/binding.c", "Library"), "any");
  zxv_export("Module75",
             zx_import("./entries/builtins_dictionary/binding.c", "Library"), "any");
}
