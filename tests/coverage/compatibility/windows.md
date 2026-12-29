# Windows import behavior

Use the pinned MinGW-w64 12.0.0 x86-64 toolchain with GCC, `nm` and `objdump`
on `PATH`, Wine 10, `xvfb-run`, Node with TypeScript support, and the current Ziran compiler,
interpreter and native runtime built in `build/`.

```sh
npm run coverage:windows -- --inventory-only
npm run coverage:windows -- --windows-samples 9 --report tests/benchmarks/coverage/windows.json
python3 tests/coverage/compatibility/test_windows_behavior.py
python3 scripts/test_site_windows.py
```

Each inventory entry is an import name qualified by its archive. The runner
checks the same sorted symbol digest, group count and total as the original
MinGW inventory. Three locally installed application libraries for EGL, GLESv2
and SQLite are identified by their exact file hashes and reported separately.
`--symbols` includes the complete pinned inventory. A run without behavior
earns zero credit.

The C99 probe links to Direct2D, DirectWrite, OLE32 and MSVCRT with MinGW (`-fno-builtin`). The PE import
table must identify every measured function in its expected DLL. Ziran compiles
the same source to one ZX image and runs it on the interpreter, portable Node
executor and Linux native backend. The six graphics observations use the matching
inputs from the [Windows recording](../direct2d/reference.txt). The Direct2D
reference reader verifies that recording against its pinned hash. Coordinates
are rounded to thousandths. Additional checks require usable objects, a rotation
around a nonzero center, opposite shears and inversion with a negative determinant.
Every check must pass on all three executors for a symbol to pass once.

The [MSVCRT recording](windows-msvcrt-wine.txt) contains the first 18 lines of
MinGW probe stdout from Windows under Wine 10.0 (Debian 10.0~repack-6), with
CRLF normalized to LF. Every measurement verifies the recording digest and
reruns the PE on private Xvfb with a fresh Wine prefix. Search results are offsets or -1 for missing
matches. Comparisons use signs. Writes report the returned offset followed by
all eight destination bytes, including padding, terminators and untouched bytes.

The [extended recording](windows-extended-wine.txt) contains the next 105 lines,
ending with `CoCreateInstance`, recorded with the same Wine version. The runner
compiles with `-include modules/direct2d/system.h` and then `-include
tests/coverage/compatibility/windows-imports.h` on MinGW. The latter uses the
system prototypes and DLL import slots for functions that MinGW can otherwise
resolve to static implementations. Only the MinGW build uses those bindings.

- Each of 22 classification functions produces eight hexadecimal masks. Bit `i`
  in group `g` records whether ASCII code `16*g+i` matched. Case mappings
  record character codes. The wide string probes include Greek and Chinese
  characters representable by one Windows wide character each.
- Conversion probes include partial parses, base selection, end offsets and
  bounded writes. Decimal parsing reports thousandths. Finite math results use
  millionths, including separate integer and fractional outputs for `modf`.
  The ordering cases check duplicates, unsuccessful searches and token offsets.
- OLE32 activation must yield a usable WIC factory that creates a 7 by 3 bitmap.
  Requesting `IID_IDWriteFactory` on that class must fail with `E_NOINTERFACE`
  and a null output. Initialization, teardown and COM methods earn no credit.

The current measurement exits with status 1 after writing the report. Wine
10 sets bit 9 in the first `iswprint` mask for horizontal tab. All three ZX
executors clear it. This import counts as failing. A repeatable run with any
mismatch records `diagnostic_timings` separately from passing `benchmark` data.

The report lists the exercised symbols and retains every other entry in the
untested count. It measures these API calls only. PE inspection establishes
linkage. The probe does not establish general Windows ABI compatibility.
Optional timings cover launch through exit including output, with one warmup
and rotating order. Each sample must repeat the validated output. The portable
measurement includes Node startup and TypeScript loading.
