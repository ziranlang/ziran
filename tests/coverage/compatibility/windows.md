# Windows import behavior

Use the pinned MinGW-w64 12.0.0 x86-64 toolchain with GCC, `nm` and `objdump`
on `PATH`, Node with TypeScript support, and the current Ziran compiler,
interpreter and native runtime built in `build/`.

```sh
npm run coverage:windows -- --inventory-only
npm run coverage:windows -- --windows-samples 9 --report tests/benchmarks/coverage/windows.json
python3 tests/coverage/compatibility/test_windows_behavior.py
```

Each inventory entry is an import name qualified by its archive. The runner
checks the same sorted symbol digest, group count and total as the original
MinGW inventory. Three locally installed application libraries for EGL, GLESv2
and SQLite are identified by their exact file hashes and reported separately.
`--symbols` includes the complete pinned inventory. A run without behavior
earns zero credit.

The C99 probe links to system Direct2D and DirectWrite with MinGW. The PE import
table must identify every measured function in its expected DLL. Ziran compiles
the same source to one ZX image and runs it on the interpreter, portable Node
executor and Linux native backend. The six named observations use the matching
inputs from the [Windows recording](../direct2d/reference.txt). The Direct2D
reference reader verifies that recording against its pinned hash. Coordinates
are rounded to thousandths. Additional checks require usable objects, a rotation
around a nonzero center, opposite shears and inversion with a negative determinant.
Every check must pass on all three executors for a symbol to pass once.

The report lists the exercised symbols and retains every other entry in the
untested count. It measures these API calls only. PE inspection establishes
linkage. No Windows binary execution or general ABI compatibility is implied.
Optional timings cover launch through exit including output, with one warmup
and rotating order. Each sample must repeat the validated output. The portable
measurement includes Node startup and TypeScript loading.
