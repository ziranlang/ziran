# Python-compatible SDK libraries in six languages

These runnable examples exercise **87 Python library imports**, including
aliases and submodules, plus the nine builtin support entries. Together they
reach **70 library entries in 28 SDK packages**. The inventory combines separately resolved aliases and builtins with imports from
`stdlib_module` in `src/compiler/frontends/python/parser.c` and checked against actual
`zx-package.json` library entries. Compiler intrinsic modules without SDK library
entries are outside this inventory.

Each frontend executes its own imports, operations and assertions on the same
portable C99 implementations. Java calls named bindings for individual module
functions, constructs objects, sequences mutations and checks results in Java.
Its C facades only reexport named module values. `values.c` supplies generic
array, record, byte, property, equality and addition primitives; it does not run
a demo or dispatch cases.

Run a complete example from the checkout:

```sh
./ziran run examples/python-libs/main.py
./ziran run examples/python-libs/main.ts
./ziran run examples/python-libs/main.js
./ziran run examples/python-libs/main.lua
./ziran run examples/python-libs/main.c
./ziran run examples/python-libs/Main.java
```

Independent non-Tk examples import only their required SDK entries; they do not pull Tk into command or browser images. Tk creates, updates and destroys real windows/widgets. Use a private display on a
headless machine; the verification scripts scrub desktop display credentials and
start `tools/private-display` for Tk. No visible desktop capture or input is needed.
Requests uses `Request.prepare()` and status codes offline and never sends a
request. File I/O creates, writes, seeks and reads an isolated file in the SDK's
portable C image filesystem, which does not access host files.

Every module also has six independent programs under `entries/<import>/` so one
failure does not conceal results for later modules. Each source names its Python
surface, package, manifest entry and C implementation. The [local matrix](MATRIX.md)
and [hashed run evidence](verification.json) distinguish actual behavior from
limited checks. The message box example opens two Tk dialogs. Choose **No** in
the first and **Cancel** in the second. Automated verification uses `xdotool`
inside a private Xvfb server to make those choices and checks both return values.

Each result records its compiler and runner hashes. A rebuild during an example
invalidates that result. Build the checkout before starting verification.

To regenerate and verify

```sh
python3 examples/python-libs/generate.py
npm run format -- examples/python-libs
npm run format:check -- examples/python-libs
make build/ziran-compile build/ziran-run
python3 examples/python-libs/verify.py --output /tmp/zx-python-examples
python3 examples/python-libs/verify-main.py --output /tmp/zx-python-main
python3 examples/python-libs/report.py /tmp/zx-python-examples/results.json /tmp/zx-python-main/results.json
```

Logs remain outside Git. `verify.py` supports repeated `--module` and
`--language` filters, fails for missing success markers or nonzero exits, and
records a result for each frontend. `report.py` refuses incomplete matrices or
source files changed after verification. Edit observable operations in `cases.py`
and rendering in `generate.py` / `aggregate.py`; new import-table or package
entries require explicit examples rather than silently disappearing.

The six aggregate programs cover 93 entries. The independent examples also
exercise `_archive_fs`, `_bz_core` and `_lz_core` in each language. They check
file reads and writes, bzip2 and XZ headers, and the bytes recovered after
compression and decompression.
The dateutil and Pendulum
examples check ISO parsing, month-end clamping, Easter dates, offsets,
recurrences, time zone lookup, date utilities and formatting. Python imports each library directly. Other frontends access the
same namespaces through the datetime SDK entry. For a filtered regeneration,
add `--aggregate` to update the complete programs too.

The math example checks fused cancellation, gamma and error functions.
The dictionary entry exercises the shared C99 factory with frontend callbacks.
The complete CPython 3.13.5 `_compat_pickle` and `_opcode_metadata` tables and mutation behavior
are compared separately by the reference fixtures.
CPython dictionary behavior is compared separately by the reference fixtures
under `tests/coverage/python/programs/dict_*.py`.

For a focused update, use `generate.py --module builtins.dictionary`,
`verify.py --module builtins.dictionary --output /tmp/zx-python-dictionary`,
and `report.py --module builtins.dictionary /tmp/zx-python-dictionary/results.json`.
The focused report preserves other rows and their original verification scope.
Pass `--aggregate-results` with the `verify-main.py` results file to refresh
the six complete programs alongside the selected imports.
