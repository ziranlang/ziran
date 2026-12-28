# Local example matrix

Generated from local ZX executions by `report.py`. See `verification.json` for source hashes, target, timestamp and diagnostics.

P = asserted behavior passed; C = limited checks only; F = failed.

| Python import / builtin surface | SDK source | Python | TS | JS | Lua | C99 | Java |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `queue` | [python-collections/queue.c](../../modules/python-collections/queue.c) | P | P | P | P | P | P |
| `_queue` | [python-collections/simple_queue.c](../../modules/python-collections/simple_queue.c) | P | P | P | P | P | P |
| `codecs` | [python-codecs/codecs.c](../../modules/python-codecs/codecs.c) | P | P | P | P | P | P |
| `_codecs` | [python-codecs/codecs.c](../../modules/python-codecs/codecs.c) | P | P | P | P | P | P |
| `encodings` | [python-codecs/encodings.c](../../modules/python-codecs/encodings.c) | P | P | P | P | P | P |
| `contextvars` | [python-contextvars/contextvars.c](../../modules/python-contextvars/contextvars.c) | P | P | P | P | P | P |
| `_contextvars` | [python-contextvars/contextvars.c](../../modules/python-contextvars/contextvars.c) | P | P | P | P | P | P |
| `io` | [python-io/io.c](../../modules/python-io/io.c) | P | P | P | P | P | P |
| `_io` | [python-io/io.c](../../modules/python-io/io.c) | P | P | P | P | P | P |
| `_pyio` | [python-io/pyio.c](../../modules/python-io/pyio.c) | P | P | P | P | P | P |
| `_stat` | [python-pathlib/stat.c](../../modules/python-pathlib/stat.c) | P | P | P | P | P | P |
| `calendar` | [python-datetime/calendar.c](../../modules/python-datetime/calendar.c) | P | P | P | P | P | P |
| `stat` | [python-pathlib/stat.c](../../modules/python-pathlib/stat.c) | P | P | P | P | P | P |
| `html` | [python-html/html.c](../../modules/python-html/html.c) | P | P | P | P | P | P |
| `keyword` | [python-keyword/keyword.c](../../modules/python-keyword/keyword.c) | P | P | P | P | P | P |
| `colorsys` | [python-colorsys/colorsys.c](../../modules/python-colorsys/colorsys.c) | P | P | P | P | P | P |
| `fnmatch` | [python-pathlib/fnmatch.c](../../modules/python-pathlib/fnmatch.c) | P | P | P | P | P | P |
| `shlex` | [python-shlex/shlex.c](../../modules/python-shlex/shlex.c) | P | P | P | P | P | P |
| `difflib` | [python-difflib/difflib.c](../../modules/python-difflib/difflib.c) | P | P | P | P | P | P |
| `_string` | [python-string/formatter.c](../../modules/python-string/formatter.c) | P | P | P | P | P | P |
| `_json` | [python/json_strings.c](../../modules/python/json_strings.c) | P | P | P | P | P | P |
| `textwrap` | [python-string/textwrap.c](../../modules/python-string/textwrap.c) | P | P | P | P | P | P |
| `genericpath` | [python-pathlib/genericpath.c](../../modules/python-pathlib/genericpath.c) | P | P | P | P | P | P |
| `_bisect` | [python-collections/bisect.c](../../modules/python-collections/bisect.c) | P | P | P | P | P | P |
| `_collections` | [python-collections/collections.c](../../modules/python-collections/collections.c) | P | P | P | P | P | P |
| `_csv` | [python-csv/csv.c](../../modules/python-csv/csv.c) | P | P | P | P | P | P |
| `_datetime` | [python-datetime/datetime.c](../../modules/python-datetime/datetime.c) | P | P | P | P | P | P |
| `_functools` | [python-itertools/functools.c](../../modules/python-itertools/functools.c) | P | P | P | P | P | P |
| `_heapq` | [python-collections/heapq.c](../../modules/python-collections/heapq.c) | P | P | P | P | P | P |
| `_operator` | [python-itertools/operator.c](../../modules/python-itertools/operator.c) | P | P | P | P | P | P |
| `_pydatetime` | [python-datetime/datetime.c](../../modules/python-datetime/datetime.c) | P | P | P | P | P | P |
| `_random` | [python-random/random.c](../../modules/python-random/random.c) | P | P | P | P | P | P |
| `_struct` | [python-struct/struct.c](../../modules/python-struct/struct.c) | P | P | P | P | P | P |
| `operator` | [python-itertools/operator.c](../../modules/python-itertools/operator.c) | P | P | P | P | P | P |
| `csv` | [python-csv/csv.c](../../modules/python-csv/csv.c) | P | P | P | P | P | P |
| `zlib` | [python-compression/zlib.c](../../modules/python-compression/zlib.c) | P | P | P | P | P | P |
| `gzip` | [python-compression/gzip.c](../../modules/python-compression/gzip.c) | P | P | P | P | P | P |
| `binascii` | [python-binascii/binascii.c](../../modules/python-binascii/binascii.c) | P | P | P | P | P | P |
| `PIL` | [pillow/pil.c](../../modules/pillow/pil.c) | P | P | P | P | P | P |
| `yaml` | [pyyaml/yaml.c](../../modules/pyyaml/yaml.c) | P | P | P | P | P | P |
| `re` | [python-re/re.c](../../modules/python-re/re.c) | P | P | P | P | P | P |
| `pathlib` | [python-pathlib/pathlib.c](../../modules/python-pathlib/pathlib.c) | P | P | P | P | P | P |
| `os.path` | [python-pathlib/os_path.c](../../modules/python-pathlib/os_path.c) | P | P | P | P | P | P |
| `posixpath` | [python-pathlib/os_path.c](../../modules/python-pathlib/os_path.c) | P | P | P | P | P | P |
| `collections` | [python-collections/collections.c](../../modules/python-collections/collections.c) | P | P | P | P | P | P |
| `heapq` | [python-collections/heapq.c](../../modules/python-collections/heapq.c) | P | P | P | P | P | P |
| `bisect` | [python-collections/bisect.c](../../modules/python-collections/bisect.c) | P | P | P | P | P | P |
| `datetime` | [python-datetime/datetime.c](../../modules/python-datetime/datetime.c) | P | P | P | P | P | P |
| `struct` | [python-struct/struct.c](../../modules/python-struct/struct.c) | P | P | P | P | P | P |
| `base64` | [python-binascii/base64.c](../../modules/python-binascii/base64.c) | P | P | P | P | P | P |
| `random` | [python-random/random.c](../../modules/python-random/random.c) | P | P | P | P | P | P |
| `statistics` | [python-statistics/statistics.c](../../modules/python-statistics/statistics.c) | P | P | P | P | P | P |
| `requests` | [requests/requests.c](../../modules/requests/requests.c) | P | P | P | P | P | P |
| `urllib.parse` | [python-urllib/urllib_parse.c](../../modules/python-urllib/urllib_parse.c) | P | P | P | P | P | P |
| `numpy` | [numpy/numpy.c](../../modules/numpy/numpy.c) | P | P | P | P | P | P |
| `numpy.linalg` | [numpy/numpy_linalg.c](../../modules/numpy/numpy_linalg.c) | P | P | P | P | P | P |
| `itertools` | [python-itertools/itertools.c](../../modules/python-itertools/itertools.c) | P | P | P | P | P | P |
| `functools` | [python-itertools/functools.c](../../modules/python-itertools/functools.c) | P | P | P | P | P | P |
| `argparse` | [python-argparse/argparse.c](../../modules/python-argparse/argparse.c) | P | P | P | P | P | P |
| `tkinter` | [tkinter/tkinter.c](../../modules/tkinter/tkinter.c) | P | P | P | P | P | P |
| `tkinter.ttk` | [tkinter/tkinter_ttk.c](../../modules/tkinter/tkinter_ttk.c) | P | P | P | P | P | P |
| `tkinter.messagebox` | [tkinter/tkinter_messagebox.c](../../modules/tkinter/tkinter_messagebox.c) | P | P | P | P | P | P |
| `hashlib` | [python/hashlib.c](../../modules/python/hashlib.c) | P | P | P | P | P | P |
| `_sha3` | [python/sha3.c](../../modules/python/sha3.c) | P | P | P | P | P | P |
| `mimetypes` | [python/mimetypes.c](../../modules/python/mimetypes.c) | P | P | P | P | P | P |
| `_blake2` | [python/blake2.c](../../modules/python/blake2.c) | P | P | P | P | P | P |
| `hmac` | [python/hmac.c](../../modules/python/hmac.c) | P | P | P | P | P | P |
| `secrets` | [python-random/secrets.c](../../modules/python-random/secrets.c) | P | P | P | P | P | P |
| `builtins.buffers` | [python/buffers.c](../../modules/python/buffers.c) | P | P | P | P | P | P |
| `builtins.io` | [python/builtin_io.c](../../modules/python/builtin_io.c) | P | P | P | P | P | P |
| `builtins.exceptions` | [python/exceptions.c](../../modules/python/exceptions.c) | P | P | P | P | P | P |
| `builtins.slices` | [python/slices.c](../../modules/python/slices.c) | P | P | P | P | P | P |
| `builtins.descriptors` | [python/descriptors.c](../../modules/python/descriptors.c) | P | P | P | P | P | P |
| `builtins.dictionary` | [python/dictionary.c](../../modules/python/dictionary.c) | P | P | P | P | P | P |
| `_compat_pickle` | [python/compat_pickle.c](../../modules/python/compat_pickle.c) | P | P | P | P | P | P |
| `_opcode_metadata` | [python/opcode_metadata.c](../../modules/python/opcode_metadata.c) | P | P | P | P | P | P |
| `_opcode` | [python/opcode.c](../../modules/python/opcode.c) | P | P | P | P | P | P |
| `builtins.floats` | [python/floats.c](../../modules/python/floats.c) | P | P | P | P | P | P |
| `builtins.system` | [python/system.c](../../modules/python/system.c) | P | P | P | P | P | P |
| `builtins.string_methods` | [python/string_methods.c](../../modules/python/string_methods.c) | P | P | P | P | P | P |
| `zoneinfo` | [python-datetime/zoneinfo.c](../../modules/python-datetime/zoneinfo.c) | P | P | P | P | P | P |
| `dateutil` | [python-datetime/datetime.c](../../modules/python-datetime/datetime.c) | P | P | P | P | P | P |
| `dateutil.parser` | [python-datetime/datetime.c](../../modules/python-datetime/datetime.c) | P | P | P | P | P | P |
| `dateutil.relativedelta` | [python-datetime/datetime.c](../../modules/python-datetime/datetime.c) | P | P | P | P | P | P |
| `dateutil.tz` | [python-datetime/datetime.c](../../modules/python-datetime/datetime.c) | P | P | P | P | P | P |
| `dateutil.easter` | [python-datetime/datetime.c](../../modules/python-datetime/datetime.c) | P | P | P | P | P | P |
| `pendulum` | [python-datetime/datetime.c](../../modules/python-datetime/datetime.c) | P | P | P | P | P | P |
| `dateutil.utils` | [python-datetime/datetime.c](../../modules/python-datetime/datetime.c) | P | P | P | P | P | P |
| `dateutil.rrule` | [python-datetime/datetime.c](../../modules/python-datetime/datetime.c) | P | P | P | P | P | P |
| `dateutil.zoneinfo` | [python-datetime/datetime.c](../../modules/python-datetime/datetime.c) | P | P | P | P | P | P |
| `os` | [python/os.c](../../modules/python/os.c) | P | P | P | P | P | P |
| `_zoneinfo` | [python-datetime/zoneinfo.c](../../modules/python-datetime/zoneinfo.c) | P | P | P | P | P | P |
| `math` | [python/special_math.c](../../modules/python/special_math.c) | P | P | P | P | P | P |
| `_archive_fs` | [python/builtin_io.c](../../modules/python/builtin_io.c) | P | P | P | P | P | P |
| `_bz_core` | [python-compression/bzip.c](../../modules/python-compression/bzip.c) | P | P | P | P | P | P |
| `_lz_core` | [python-compression/lzma.c](../../modules/python-compression/lzma.c) | P | P | P | P | P | P |

The six complete entry points: python passed (93 entries), ts passed (93 entries), js passed (93 entries), lua passed (93 entries), c99 passed (93 entries), java passed (93 entries).

The Tk examples verify No and Cancel responses from real dialogs on a private display.

The descriptor row comes from a separate focused six-frontend run. Earlier individual rows retain their original hashes and run scope.

The complete entry-point results above retain their earlier input hashes. The current inventory contains 96 entries. This focused update did not rerun the aggregate programs.
