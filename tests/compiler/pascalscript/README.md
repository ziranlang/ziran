# Pascal Script CLI regression checks

From the SDK root, run `python3 tests/compiler/pascalscript/audit.py`.
The checkout's `./ziran build` compiles each original fixture to a fresh
temporary image. `./ziran run` executes three standalone images and the
runner compares stdout exactly. Negative cases must fail at the expected
source location with the expected diagnostic and leave no image. These
fixtures also check a mixed-case `.Script` event-only build and the same host call with and without
a synthetic provider. They clear `ZIRAN_PS_BINDINGS` for reproducible unbound compilation.

## Independent compiler checks

Run `tests/compiler/pascalscript/check-units.sh` to compile the parser and
run the lexer, include, event registration and host binding tests. To offload
these checks, append a runner command that preserves stdin and exit status.
The script preprocesses the current C sources locally. The runner needs a
compatible system ABI, `cc` and a POSIX shell. It uses a temporary directory
for each test. Keep the full CLI audit on the machine with the current SDK.

## External corpus

```sh
python3 tests/compiler/pascalscript/audit.py "$CORPUS"
python3 tests/compiler/pascalscript/audit.py "$CORPUS" --inventory "$REPORT" \
  --host Actions --host States --host Utils
```

Use a trusted local root. Each `.script` file (case insensitive) is passed
in place to `./ziran build`. Corpus images are never executed. The compiler
can resolve includes and inherits the environment, including any external
`ZIRAN_PS_BINDINGS` descriptor supported by the checkout. Keep external
sources, descriptors and reports outside the SDK.

`--inventory -` reads the interpreter's Markdown report on stdin. The four
columns are Script (relative path), Entry (`yes` or `include`), Result
(`compiles` or `rejected` for entries) and Detail. Entries marked `blank,`
are counted separately. The final JSON object compares first diagnostics by
inventory group. Helpers are probed independently even if the interpreter
only compiles them inside entries. Extra files appear under `unlisted`.

`host` means the compiler explicitly requested a binding. Repeated `--host`
options limit that count to known namespaces. Other dotted names become
`unresolved-member`. Unknown names and types stay `unresolved`. Missing
entry bodies, unsupported directives, include I/O and TypeScript diagnostics
have separate categories. `language` covers remaining source diagnostics.
A first error can hide later failures. Compilation alone cannot verify event
dispatch or host behavior.

`--details` emits one JSON line per file before the summary. Keep it local
because paths and diagnostics may contain private information. Tool errors,
missing inventory files and empty inputs fail the audit. Use `--strict` to
also fail on any compilation rejection.

Each invocation runs in a separate process group. On timeout or interruption,
the audit stops the compiler and its helpers before leaving the temporary
directory. On Linux, bound each process to 2 GiB of address space while
investigating a large input with the command below. Check tool errors
separately from language diagnostics.

```sh
prlimit --as=2147483648 -- python3 tests/compiler/pascalscript/audit.py "$CORPUS"
```
